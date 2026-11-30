#include "fetch/fetch_tlsclient.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <glaze/glaze.hpp>

#include "fetch/fetch.hpp"

namespace fetch {

struct TlscResult {
    int status = 0;
    std::map<std::string, std::string> headers;
    std::string body;
    int body_len = 0; // glaze key: body_len
    std::string error;
};

struct TlscSpec {
    std::string profile;
    std::string url;
    std::string method;
    std::vector<std::array<std::string, 2>> headers; // glaze -> JSON arrays
    std::vector<std::string> header_order;
    std::string body;
    std::string proxy;
    int timeout_s = 0; // glaze key: timeout_s
    bool follow_redirects = true; // glaze key: follow_redirects
    int max_body = 0; // glaze key: max_body; <=0 means untruncated in the shim
};

namespace {

// C ABI exported by the Go c-shared shim (fetch/tlsclient).
using TlscFetchFn = char* (*)(char* json_spec);
using TlscFreeFn = void (*)(char* p);

TlscFetchFn g_tlsc_fetch = nullptr;
TlscFreeFn g_tlsc_free = nullptr;
std::once_flag g_once;
std::string g_lib_path;





void load_shim() {
    // ponytail: load once, no dlclose; process lifetime. No silent fallback.
    if (g_lib_path.empty()) {
        return;
    }
    void* h = dlopen(g_lib_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (h == nullptr) {
        return;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto sym_fetch = reinterpret_cast<TlscFetchFn>(dlsym(h, "tlsc_fetch"));
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    auto sym_free = reinterpret_cast<TlscFreeFn>(dlsym(h, "tlsc_free"));
    if (sym_fetch == nullptr || sym_free == nullptr) {
        return;
    }
    g_tlsc_fetch = sym_fetch;
    g_tlsc_free = sym_free;
}

Result error_result(std::string msg) {
    Result r;
    r.error = std::move(msg);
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
    for (const auto& h : req.headers) {
        spec.headers.push_back({h.first, h.second});
    }
    // curl path sends these via CURLOPT_HTTPHEADER; mirror them for tls-client.
    if (!req.accept_header.empty()) { spec.headers.push_back({"Accept", req.accept_header}); }
    if (!req.ua_header.empty()) { spec.headers.push_back({"User-Agent", req.ua_header}); }

    std::string json_spec = glz::write_json(spec).value_or("{}");
    // Mutable buffer: Go reads NUL-terminated string; append a NUL for safety.
    std::string buf = json_spec;
    buf.push_back('\0');
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast) C ABI takes char*.
    char* raw = g_tlsc_fetch(const_cast<char*>(buf.c_str()));
    if (raw == nullptr) {
        return error_result("tlsclient shim returned null");
    }
    std::string json_result(raw);
    g_tlsc_free(raw);

    TlscResult tr;
    if (auto err = glz::read_json(tr, json_result); err) {
        return error_result("tlsclient shim returned unparseable JSON");
    }
    if (!tr.error.empty()) {
        return error_result(tr.error);
    }

    Result r;
    r.status = tr.status;
    r.body = std::move(tr.body);
    // Lowercased keys, last write wins (same as the libcurl sink).
    for (auto& [k, v] : tr.headers) {
        std::string key = k;
        std::transform(key.begin(), key.end(), key.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        r.headers[std::move(key)] = v;
    }
    return r;
}

} // namespace fetch
