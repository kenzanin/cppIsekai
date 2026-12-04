#include "fetch/fetch_wreq.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>

namespace fetch {
namespace {

// C ABI of libwreq_ffi.so (third_party/wreq-ffi/wreq.h), declared locally so
// the build never needs the vendor header on the include path.
struct WiResponse {
    long long status;
    char* body;
    size_t body_len;
    char* headers;    // JSON object
    char* set_cookie; // JSON array of raw Set-Cookie lines
    char* url;        // final url
};
struct WiOpts {
    const char* proxy;
    long long timeout_ms;
    long long connect_timeout_ms;
};

using WiNew = void* (*)(const char*);
using WiFree = void (*)(void*);
using WiRequest = int (*)(void*, const char*, const char*, const char*, const char*, size_t, const WiOpts*, WiResponse*);
using WiProfiles = char* (*)();
using WiLastError = char* (*)();
using WiFreeStr = void (*)(char*);
using WiFreeBytes = void (*)(unsigned char*, size_t);

struct Api {
    WiNew create{};
    WiFree destroy{};
    WiRequest request{};
    WiLastError last_error{};
    WiFreeStr free_str{};
    WiFreeBytes free_bytes{};
};

Api g_api;                    // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): one engine per process
std::string g_lib_path;       // set at boot, before any request
std::once_flag g_load_once;

void load_library() {
    if (g_lib_path.empty()) {
        return;
    }
    void* h = dlopen(g_lib_path.c_str(), RTLD_NOW | RTLD_LOCAL); // no dlclose: process lifetime
    if (h == nullptr) {
        const char* why = dlerror();
        spdlog::error("[fetch] wreq: dlopen {} failed: {}", g_lib_path, why == nullptr ? "?" : why);
        return;
    }
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): POSIX dlsym ABI
    g_api.create = reinterpret_cast<WiNew>(dlsym(h, "wi_new"));
    g_api.destroy = reinterpret_cast<WiFree>(dlsym(h, "wi_free"));
    g_api.request = reinterpret_cast<WiRequest>(dlsym(h, "wi_request_opts"));
    g_api.last_error = reinterpret_cast<WiLastError>(dlsym(h, "wi_last_error"));
    g_api.free_str = reinterpret_cast<WiFreeStr>(dlsym(h, "wi_free_str"));
    g_api.free_bytes = reinterpret_cast<WiFreeBytes>(dlsym(h, "wi_free_bytes"));
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    if (g_api.create == nullptr || g_api.destroy == nullptr || g_api.request == nullptr ||
        g_api.last_error == nullptr || g_api.free_str == nullptr || g_api.free_bytes == nullptr) {
        spdlog::error("[fetch] wreq: {} is missing a required symbol", g_lib_path);
        g_api = {};
    }
}

std::string take_error() {
    char* p = g_api.last_error != nullptr ? g_api.last_error() : nullptr;
    if (p == nullptr) {
        return "wreq: unknown transport error";
    }
    std::string s(p);
    g_api.free_str(p);
    return s;
}

Result error_result(std::string msg) {
    Result r;
    r.error = std::move(msg);
    return r;
}

// ---------------------------------------------------------------- cookies

struct Cookie {
    std::string domain;  // no leading dot
    bool subdomains{};
    std::string path{"/"};
    bool secure{};
    std::int64_t expires{}; // 0 = session
    std::string name;
    std::string value;
};

struct UrlParts {
    std::string host;
    std::string path{"/"};
    bool https{};
};

UrlParts split_url(std::string_view url) {
    UrlParts out;
    out.https = url.starts_with("https://");
    const auto scheme = url.find("://");
    std::string_view rest = scheme == std::string_view::npos ? url : url.substr(scheme + 3);
    const auto slash = rest.find('/');
    std::string_view authority = slash == std::string_view::npos ? rest : rest.substr(0, slash);
    out.path = slash == std::string_view::npos ? "/" : std::string(rest.substr(slash));
    if (const auto at = authority.rfind('@'); at != std::string_view::npos) {
        authority = authority.substr(at + 1);
    }
    if (const auto colon = authority.rfind(':'); colon != std::string_view::npos && authority.find(']') == std::string_view::npos) {
        authority = authority.substr(0, colon);
    }
    out.host = std::string(authority);
    std::ranges::transform(out.host, out.host.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool domain_matches(std::string_view host, const Cookie& c) {
    if (host == c.domain) {
        return true;
    }
    if (!c.subdomains || host.size() <= c.domain.size()) {
        return false;
    }
    const auto tail = host.substr(host.size() - c.domain.size());
    return tail == c.domain && host[host.size() - c.domain.size() - 1] == '.';
}

bool path_matches(std::string_view req_path, const std::string& cpath) {
    if (cpath.empty() || cpath == "/") {
        return true;
    }
    return req_path.starts_with(cpath);
}

std::int64_t now_s() { return std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()); }

// HTTP-date (RFC 7231) -> unix seconds; 0 when unparseable.
std::int64_t http_date(std::string_view s) {
    std::tm tm{};
    std::istringstream in{std::string(s)};
    in >> std::get_time(&tm, "%a, %d %b %Y %H:%M:%S");
    if (in.fail()) {
        return 0;
    }
    return static_cast<std::int64_t>(timegm(&tm));
}

std::vector<Cookie> read_jar(const std::string& path) {
    std::vector<Cookie> out;
    std::ifstream in(path);
    if (!in) {
        return out;
    }
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
            line.pop_back();
        }
        // Netscape: domain \t subdomains \t path \t secure \t expiry \t name \t value
        // HttpOnly cookies arrive as "#HttpOnly_.example.com".
        bool http_only = false;
        if (line.starts_with("#HttpOnly_")) {
            http_only = true;
            line.erase(0, 10);
        } else if (line.empty() || line.front() == '#') {
            continue;
        }
        std::vector<std::string> f;
        std::string field;
        std::istringstream row(line);
        while (std::getline(row, field, '\t')) {
            f.push_back(field);
        }
        if (f.size() < 7) {
            continue;
        }
        Cookie c;
        c.domain = f[0];
        if (!c.domain.empty() && c.domain.front() == '.') {
            c.domain.erase(0, 1);
            c.subdomains = true;
        }
        std::ranges::transform(c.domain, c.domain.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        c.subdomains = c.subdomains || f[1] == "TRUE";
        c.path = f[2];
        c.secure = f[3] == "TRUE";
        c.expires = std::atoll(f[4].c_str());
        c.name = f[5];
        c.value = f[6];
        (void)http_only; // jar keeps the HttpOnly spelling on rewrite
        out.push_back(std::move(c));
    }
    return out;
}

std::string cookie_header(const std::string& jar_path, const UrlParts& u) {
    if (jar_path.empty()) {
        return {};
    }
    const std::int64_t now = now_s();
    std::vector<const Cookie*> hits;
    for (const auto& c : read_jar(jar_path)) {
        if (c.expires != 0 && c.expires <= now) continue;
        if (c.secure && !u.https) continue;
        if (!domain_matches(u.host, c)) continue;
        if (!path_matches(u.path, c.path)) continue;
        hits.push_back(&c);
    }
    // Longest path first (RFC 6265 order); stable within equal paths.
    std::ranges::stable_sort(hits, [](const Cookie* a, const Cookie* b) { return a->path.size() > b->path.size(); });
    std::string out;
    for (const Cookie* c : hits) {
        if (!out.empty()) out += "; ";
        out += c->name;
        out += '=';
        out += c->value;
    }
    return out;
}

std::string trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return std::string(s);
}

/** \brief Merge one raw Set-Cookie line into the jar (path may not exist).
 *  Session cookies get expiry 0; a Max-Age/Expires in the past deletes. */
void merge_set_cookie(const std::string& jar_path, std::string_view line, const UrlParts& u) {
    if (jar_path.empty()) {
        return;
    }
    const auto semi = line.find(';');
    const std::string_view pair = semi == std::string_view::npos ? line : line.substr(0, semi);
    const auto eq = pair.find('=');
    if (eq == std::string_view::npos) {
        return;
    }
    Cookie c;
    c.name = trim(pair.substr(0, eq));
    c.value = trim(pair.substr(eq + 1));
    if (c.name.empty()) {
        return;
    }
    c.domain = u.host;
    std::string_view rest = semi == std::string_view::npos ? std::string_view{} : line.substr(semi + 1);
    std::int64_t max_age = -1;
    while (!rest.empty()) {
        const auto next = rest.find(';');
        const std::string_view attr = rest.substr(0, next);
        rest = next == std::string_view::npos ? std::string_view{} : rest.substr(next + 1);
        const auto aeq = attr.find('=');
        std::string key = trim(attr.substr(0, aeq));
        std::ranges::transform(key, key.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        const std::string val = aeq == std::string_view::npos ? std::string{} : trim(attr.substr(aeq + 1));
        if (key == "domain" && !val.empty()) {
            c.domain = val.front() == '.' ? val.substr(1) : val;
            c.subdomains = true;
            std::ranges::transform(c.domain, c.domain.begin(),
                                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        } else if (key == "path" && !val.empty()) {
            c.path = val;
        } else if (key == "secure") {
            c.secure = true;
        } else if (key == "max-age") {
            max_age = std::atoll(val.c_str());
            c.expires = max_age <= 0 ? 0 : now_s() + max_age;
        } else if (key == "expires") {
            if (max_age < 0) c.expires = http_date(val);
        }
    }

    std::vector<Cookie> jar = read_jar(jar_path);
    const bool drop = (max_age == 0) || (c.expires != 0 && c.expires <= now_s());
    auto same = [&](const Cookie& x) { return x.domain == c.domain && x.path == c.path && x.name == c.name; };
    jar.erase(std::remove_if(jar.begin(), jar.end(), same), jar.end());
    if (!drop) {
        jar.push_back(c);
    }

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(jar_path).parent_path(), ec);
    std::ofstream out(jar_path, std::ios::trunc);
    if (!out) {
        return;
    }
    out << "# Netscape HTTP Cookie File\n";
    for (const auto& x : jar) {
        out << x.domain << '\t' << (x.subdomains ? "TRUE" : "FALSE") << '\t' << (x.path.empty() ? "/" : x.path)
            << '\t' << (x.secure ? "TRUE" : "FALSE") << '\t' << x.expires << '\t' << x.name << '\t' << x.value
            << '\n';
    }
}

// ---------------------------------------------------------------- clients

struct Client {
    void* handle{};
};

std::mutex g_clients_mu;
std::map<std::string, Client> g_clients; // profile + '\x1f' + jar

void* client_for(const std::string& profile, const std::string& jar) {
    const std::string key = profile + '\x1f' + jar;
    const std::scoped_lock lock(g_clients_mu);
    if (const auto it = g_clients.find(key); it != g_clients.end()) {
        return it->second.handle;
    }
    void* h = g_api.create(profile.c_str());
    if (h == nullptr) {
        spdlog::warn("[fetch] wreq: wi_new('{}') failed: {}", profile, take_error());
        return nullptr;
    }
    spdlog::debug("[fetch] wreq: new client profile='{}' jar='{}'", profile, jar);
    g_clients.emplace(key, Client{h});
    return h;
}

} // namespace

void configure_wreq(const std::string& lib_path) { g_lib_path = lib_path; }

std::string wreq_profile(std::string_view profile) {
    // wreq has no chrome_150/152/154; clamp to the newest Chrome it knows.
    // Must run BEFORE the exact-key pass-through below (those names use '_' too).
    static constexpr std::string_view kDefault = "chrome_149";
    if (profile == "chrome_150" || profile == "chrome_152" || profile == "chrome_154") {
        return std::string(kDefault);
    }
    // Exact wreq keys: family + '_' (chrome_131, firefox_147, safari_ios26).
    const auto underscore = profile.find('_');
    if (underscore != std::string_view::npos && underscore > 0) {
        return std::string(profile);
    }
    // Curl-impersonate spellings the manifests/host still carry.
    static const std::map<std::string_view, std::string_view> kLegacy{
        {"chrome99", "chrome_131"},   {"chrome100", "chrome_131"},  {"chrome101", "chrome_131"},
        {"chrome104", "chrome_131"},  {"chrome107", "chrome_131"},  {"chrome110", "chrome_131"},
        {"chrome116", "chrome_149"},  {"chrome124", "chrome_149"},  {"chrome131", "chrome_149"},
        {"chrome136", "chrome_149"},  {"chrome150", "chrome_149"},  {"chrome154", "chrome_149"},
        {"edge99", "edge_131"},       {"edge101", "edge_131"},
        {"safari15_3", "safari15_3"}, {"safari15_5", "safari15_5"},
        {"ff115", "firefox_147"},     {"ff117", "firefox_147"},     {"ff120", "firefox_147"},
        {"ff153", "firefox_147"},     {"ff154", "firefox_147"},     {"ff155", "firefox_147"},
        {"firefox153", "firefox_147"}, {"firefox154", "firefox_147"}, {"firefox155", "firefox_147"},
        {"tor145", "firefox_147"},
    };
    if (const auto it = kLegacy.find(profile); it != kLegacy.end()) {
        return std::string(it->second);
    }
    return std::string(kDefault);
}

Result wreq_fetch(const Request& req, std::string_view profile, const std::string& proxy) {
    std::call_once(g_load_once, load_library);
    if (g_lib_path.empty()) {
        return error_result("fetch_wreq_lib is not set (the wreq engine is the only engine)");
    }
    if (g_api.request == nullptr) {
        return error_result("wreq shared library failed to load: " + g_lib_path);
    }

    // plain = no emulation; a per-plugin tls_profile pin wins over the mapped caller profile.
    std::string emulation;
    if (!req.plain) {
        emulation = wreq_profile(req.tls_profile.empty() ? profile : std::string_view(req.tls_profile));
        if (emulation != profile) {
            spdlog::debug("[fetch] wreq: profile '{}' -> '{}'", profile, emulation);
        }
    }
    void* client = client_for(emulation, req.cookie_jar);
    if (client == nullptr) {
        return error_result("wreq client unavailable for profile '" + emulation + "'");
    }

    const UrlParts parts = split_url(req.url);
    std::map<std::string, std::string> headers(req.headers.begin(), req.headers.end());
    if (!req.accept_header.empty()) {
        headers["Accept"] = req.accept_header;
    }
    if (!req.ua_header.empty()) {
        headers["User-Agent"] = req.ua_header;
    }
    if (const std::string cookies = cookie_header(req.cookie_jar, parts); !cookies.empty()) {
        headers["Cookie"] = cookies; // host-owned jar (D3): the FFI jar stays unused
    }
    std::string headers_json;
    if (const auto w = glz::write_json(headers)) {
        headers_json = *w;
    } else {
        return error_result("wreq: headers encode failed");
    }

    const std::string method = req.method.empty() ? "GET" : req.method;
    WiOpts opts{proxy.empty() ? nullptr : proxy.c_str(), req.timeout_ms > 0 ? req.timeout_ms : 30000, 0};
    WiResponse resp{};

    Result out;
    const auto started = std::chrono::steady_clock::now();
    for (int attempt = 0;; ++attempt) {
        resp = {};
        const int rc = g_api.request(client, method.c_str(), req.url.c_str(), headers_json.c_str(), req.body.data(),
                                     req.body.size(), &opts, &resp);
        if (rc == 0) {
            break;
        }
        out.error = take_error();
        // Keep-alive makes this rare; one retry on an idempotent request.
        if (attempt >= 1 || method != "GET") {
            spdlog::debug("[fetch] wreq: {} {} failed: {}", method, req.url, out.error);
            return out;
        }
        spdlog::debug("[fetch] wreq: {} {} failed ({}), retrying", method, req.url, out.error);
    }
    const auto elapsed_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    spdlog::debug("[fetch] wreq: {} {} -> {} {}B {}ms{}", method, req.url, resp.status, resp.body_len, elapsed_ms,
                  req.plain ? " (plain)" : "");

    out.status = static_cast<long>(resp.status);
    if (resp.body != nullptr) {
        out.body.assign(resp.body, resp.body_len);
        g_api.free_bytes(reinterpret_cast<unsigned char*>(resp.body), resp.body_len + 1); // NOLINT: C ABI ownership
    }
    if (req.max_body > 0 && out.body.size() > static_cast<size_t>(req.max_body)) {
        out.body.resize(static_cast<size_t>(req.max_body));
    }
    if (resp.headers != nullptr) {
        if (auto parsed = glz::read_json<std::map<std::string, std::string>>(std::string_view(resp.headers));
            parsed.has_value()) {
            for (auto& [key, v] : *parsed) {
                std::string name = key;
                std::ranges::transform(name, name.begin(),
                                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                out.headers[std::move(name)] = std::move(v);
            }
        } else {
            spdlog::debug("[fetch] wreq: unparseable headers json: {}", resp.headers);
        }
        g_api.free_str(resp.headers);
    }
    if (resp.set_cookie != nullptr) {
        if (auto lines = glz::read_json<std::vector<std::string>>(std::string_view(resp.set_cookie));
            lines.has_value()) {
            for (const auto& line : *lines) {
                merge_set_cookie(req.cookie_jar, line, parts);
            }
        }
        g_api.free_str(resp.set_cookie);
    }
    if (resp.url != nullptr) {
        g_api.free_str(resp.url);
    }
    return out;
}

} // namespace fetch
