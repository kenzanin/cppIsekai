#include "fetch/fetch_tlsclient.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <msgpack.h>

#include "fetch/fetch.hpp"

namespace fetch {

struct TlscSpec {
    std::string profile;
    std::string url;
    std::string method;
    std::vector<std::array<std::string, 2>> headers; // msgpack array of 2-string arrays
    std::vector<std::string> header_order;
    std::string body;
    std::string proxy;
    int timeout_s = 0;
    bool follow_redirects = true;
    int max_body = 0; // <=0 means untruncated in the shim
};

namespace {

// C ABI exported by the Go c-shared shim (fetch/tlsclient). MessagePack is
// binary, so both directions pass (pointer, length) -- never NUL-terminated
// text. The result buffer is freed through tlsc_free.
using TlscFetchFn = char* (*)(const char* spec, int spec_len, int* out_len);
using TlscFreeFn = void (*)(char* p);

TlscFetchFn g_tlsc_fetch = nullptr;
TlscFreeFn g_tlsc_free = nullptr;
std::once_flag g_once;
std::string g_lib_path;

void load_shim() {
    // ponytail: load once, no dlclose; process lifetime. No silent fallback.
    if (g_lib_path.empty()) return;
    void* h = dlopen(g_lib_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (h == nullptr) return;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto sym_fetch = reinterpret_cast<TlscFetchFn>(dlsym(h, "tlsc_fetch"));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto sym_free = reinterpret_cast<TlscFreeFn>(dlsym(h, "tlsc_free"));
    if (sym_fetch == nullptr || sym_free == nullptr) return;
    g_tlsc_fetch = sym_fetch;
    g_tlsc_free = sym_free;
}

Result error_result(std::string msg) {
    Result r;
    r.error = std::move(msg);
    return r;
}

void pack_str(msgpack_packer& pk, std::string_view s) {
    msgpack_pack_str(&pk, s.size());
    if (!s.empty()) msgpack_pack_str_body(&pk, s.data(), s.size());
}

void pack_bin(msgpack_packer& pk, std::string_view s) {
    msgpack_pack_bin(&pk, s.size());
    if (!s.empty()) msgpack_pack_bin_body(&pk, s.data(), s.size());
}

void pack_kv_str(msgpack_packer& pk, std::string_view k, std::string_view v) {
    pack_str(pk, k);
    pack_str(pk, v);
}

std::string pack_spec(const TlscSpec& s) {
    msgpack_sbuffer sb;
    msgpack_sbuffer_init(&sb);
    msgpack_packer pk;
    msgpack_packer_init(&pk, &sb, msgpack_sbuffer_write);

    msgpack_pack_map(&pk, 10); // profile url method headers header_order body proxy timeout_s follow_redirects max_body
    pack_kv_str(pk, "profile", s.profile);
    pack_kv_str(pk, "url", s.url);
    pack_kv_str(pk, "method", s.method);

    pack_str(pk, "headers");
    msgpack_pack_array(&pk, s.headers.size());
    for (const auto& kv : s.headers) {
        msgpack_pack_array(&pk, 2);
        pack_str(pk, kv[0]);
        pack_str(pk, kv[1]);
    }

    pack_str(pk, "header_order");
    msgpack_pack_array(&pk, s.header_order.size());
    for (const auto& h : s.header_order) pack_str(pk, h);

    pack_str(pk, "body");
    pack_bin(pk, s.body); // bin, not str: request bodies may hold raw bytes
    pack_kv_str(pk, "proxy", s.proxy);

    pack_str(pk, "timeout_s");
    msgpack_pack_int(&pk, s.timeout_s);
    pack_str(pk, "follow_redirects");
    if (s.follow_redirects) {
        msgpack_pack_true(&pk);
    } else {
        msgpack_pack_false(&pk);
    }
    pack_str(pk, "max_body");
    msgpack_pack_int(&pk, s.max_body);

    std::string out(sb.data, sb.size);
    msgpack_sbuffer_destroy(&sb);
    return out;
}

std::string object_string(const msgpack_object& o) {
    if (o.type == MSGPACK_OBJECT_STR) return std::string(o.via.str.ptr, o.via.str.size);
    if (o.type == MSGPACK_OBJECT_BIN) return std::string(o.via.bin.ptr, o.via.bin.size);
    return {};
}

Result unpack_result(std::string_view buf) {
    msgpack_unpacked unpacked;
    msgpack_unpacked_init(&unpacked);
    size_t offset = 0;
    if (msgpack_unpack_next(&unpacked, buf.data(), buf.size(), &offset) != MSGPACK_UNPACK_SUCCESS) {
        msgpack_unpacked_destroy(&unpacked);
        return error_result("tlsclient shim returned unparseable msgpack");
    }

    Result r;
    const msgpack_object& root = unpacked.data;
    if (root.type != MSGPACK_OBJECT_MAP) {
        msgpack_unpacked_destroy(&unpacked);
        return error_result("tlsclient shim returned a non-map msgpack object");
    }
    for (uint32_t i = 0; i < root.via.map.size; ++i) {
        const auto& kv = root.via.map.ptr[i];
        const std::string key = object_string(kv.key);
        const msgpack_object& v = kv.val;
        if (key == "status" && v.type == MSGPACK_OBJECT_POSITIVE_INTEGER) {
            r.status = static_cast<long>(v.via.u64);
        } else if (key == "body" && (v.type == MSGPACK_OBJECT_BIN || v.type == MSGPACK_OBJECT_STR)) {
            r.body = object_string(v);
        } else if (key == "error") {
            r.error = object_string(v);
        } else if (key == "headers" && v.type == MSGPACK_OBJECT_MAP) {
            for (uint32_t j = 0; j < v.via.map.size; ++j) {
                const auto& h = v.via.map.ptr[j];
                std::string name = object_string(h.key);
                std::transform(name.begin(), name.end(), name.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                r.headers[std::move(name)] = object_string(h.val);
            }
        }
    }
    msgpack_unpacked_destroy(&unpacked);
    return r;
}

} // namespace

void configure_tlsclient(const std::string& lib_path) { g_lib_path = lib_path; }

Result tlsclient_fetch(const Request& req, std::string_view profile, const std::string& proxy) {
    std::call_once(g_once, load_shim);
    if (g_lib_path.empty()) {
        return error_result("tlsclient engine selected but fetch_tlsclient_lib is not set");
    }
    if (g_tlsc_fetch == nullptr || g_tlsc_free == nullptr) {
        return error_result("tlsclient shared library failed to load: " + g_lib_path);
    }

    TlscSpec spec;
    // plain = skip impersonation entirely; a pinned tls_client profile wins over the mapped curl profile.
    if (!req.plain) {
        spec.profile = req.tls_profile.empty() ? std::string(tlsclient_profile(profile)) : req.tls_profile;
    }
    spec.header_order = req.header_order;
    spec.follow_redirects = req.follow_redirects;
    spec.max_body = static_cast<int>(req.max_body);
    spec.url = req.url;
    spec.method = req.method.empty() ? "GET" : req.method;
    spec.body = req.body;
    spec.proxy = proxy;
    // Go shim takes integer seconds; round up.
    if (req.timeout_ms > 0) {
        spec.timeout_s = static_cast<int>((req.timeout_ms + 999) / 1000);
    }
    spec.headers.reserve(req.headers.size() + 2);
    for (const auto& h : req.headers) spec.headers.push_back({h.first, h.second});
    // curl path sends these via CURLOPT_HTTPHEADER; mirror them for tls-client.
    if (!req.accept_header.empty()) spec.headers.push_back({"Accept", req.accept_header});
    if (!req.ua_header.empty()) spec.headers.push_back({"User-Agent", req.ua_header});

    const std::string packed = pack_spec(spec);
    for (int attempt = 0;; ++attempt) {
        int out_len = 0;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast) legacy C ABI.
        char* raw = g_tlsc_fetch(packed.data(), static_cast<int>(packed.size()), &out_len);
        if (raw == nullptr) return error_result("tlsclient shim returned null");
        std::string result_buf(raw, static_cast<size_t>(out_len));
        g_tlsc_free(raw);

        Result r = unpack_result(result_buf);
        // CF resets are per-connection flaky (~25% on fanfox); retries for idempotent GETs only.
        if (r.error.empty() || attempt >= 2 || spec.method != "GET" ||
            r.error.find("connection reset") == std::string::npos)
            return r;
    }
}

} // namespace fetch
