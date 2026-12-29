#include <glaze/glaze.hpp>
#include "core/fetch/fetch_engine.hpp"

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

#include <spdlog/spdlog.h>

namespace fetch {
namespace {

// C ABI of libisekai_req.so (third_party/isekai-req/isekai_req.h), declared
// locally so the build never needs the vendor header on the include path.
struct IsekaiResponse {
    long long status;
    char* body;
    size_t body_len;
    char* headers;    // JSON object ("{}" on the plain-curl engine)
    char* set_cookie; // JSON array of raw Set-Cookie lines
    char* url;        // final url
};
struct IsekaiOpts {
    const char* proxy;
    long long timeout_ms;
    long long connect_timeout_ms;
};

using IsekaiNew = void* (*)(const char*, const char*, const char*, void*); // engine, profile, opts json, jar source
using IsekaiFree = void (*)(void*);
using IsekaiRequest = int (*)(void*, const char*, const char*, const char*, const char*, size_t, const IsekaiOpts*,
                             IsekaiResponse*);
using IsekaiCanonical = char* (*)(const char*, int); // name, engine number (1 wreq, 3 rci)
using IsekaiProfiles = char* (*)();
using IsekaiRciProfiles = char* (*)();
using IsekaiLastError = char* (*)();
using IsekaiFreeStr = void (*)(char*);
using IsekaiFreeBytes = void (*)(unsigned char*, size_t);
using IsekaiSetLevel = void (*)(int);
using IsekaiSetSink = void (*)(void (*)(int, const char*, void*), void*);

struct Api {
    IsekaiNew client_new{};
    IsekaiFree destroy{};
    IsekaiRequest request{};
    IsekaiCanonical canonical{};
    IsekaiProfiles profiles{};
    IsekaiRciProfiles rci_profiles{};
    IsekaiLastError last_error{};
    IsekaiFreeStr free_str{};
    IsekaiFreeBytes free_bytes{};
    IsekaiSetLevel set_level{};
    IsekaiSetSink set_sink{};
};

Api g_api;               // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): one engine per process
std::string g_lib_path;  // set at boot, before any request
std::string g_engine = "wreq"; // [fetch] engine: wreq | curl | rci
std::once_flag g_load_once;
// Highest chrome<N> each engine carries, learned once per engine (0 = unknown).
std::map<std::string, int> g_max_chrome_by_engine;

/** \brief Engine number the library expects: 1 wreq, 2 plain curl, 3 rci. */
int engine_number(std::string_view id) {
    if (id == "rci") {
        return 3;
    }
    if (id == "curl") {
        return 2;
    }
    return 1;
}

/** \brief Learn the Chrome ceiling from \p engine's own profile list, so
 *  a newer pin (chrome150) is clamped without calling the resolver that logs an
 *  ERROR for a name the engine does not have. */
int learn_profile_ceiling(std::string_view engine) {
    IsekaiProfiles list = g_api.profiles;
    if (engine_number(engine) == 3 && g_api.rci_profiles != nullptr) {
        list = g_api.rci_profiles;
    }
    if (list == nullptr) {
        return 0;
    }
    char* raw = list();
    if (raw == nullptr) {
        return 0;
    }
    const std::string json(raw);
    g_api.free_str(raw);
    int max_chrome = 0;
    constexpr std::string_view kTag = "\"chrome";
    for (std::size_t at = json.find(kTag); at != std::string::npos; at = json.find(kTag, at)) {
        at += kTag.size();
        std::size_t i = at;
        int version = 0;
        while (i < json.size() && std::isdigit(static_cast<unsigned char>(json[i])) != 0) {
            version = version * 10 + (json[i] - '0');
            ++i;
        }
        if (i > at && (i >= json.size() || json[i] == '"')) {
            max_chrome = std::max(max_chrome, version);
        }
    }
    return max_chrome;
}

/** \brief Ceiling of \p engine, learned on first use and cached per engine. */
int max_chrome(std::string_view engine) {
    const std::string key(engine);
    if (const auto it = g_max_chrome_by_engine.find(key); it != g_max_chrome_by_engine.end()) {
        return it->second;
    }
    const int ceiling = learn_profile_ceiling(engine);
    g_max_chrome_by_engine.emplace(key, ceiling);
    return ceiling;
}

/** \brief Newest emulation profile \p engine carries (chrome149
 *  until the library says otherwise). */
std::string default_profile(std::string_view engine) {
    if (const int max = max_chrome(engine); max > 0) {
        return "chrome" + std::to_string(max);
    }
    return engine_number(engine) == 3 ? "chrome150" : "chrome149";
}

/** \brief chrome version a pin names ("chrome_150" / "Chrome 150" -> 150), else 0. */
int chrome_pin(std::string_view name) {
    std::string low;
    for (const char c : name) {
        if (c != '_' && c != '-' && c != ' ') {
            low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    constexpr std::string_view kPrefix = "chrome";
    if (!low.starts_with(kPrefix)) {
        return 0;
    }
    const std::string_view rest = std::string_view(low).substr(kPrefix.size());
    int version = 0;
    for (const char c : rest) {
        if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
            return 0;
        }
        version = version * 10 + (c - '0');
    }
    return rest.empty() ? 0 : version;
}

/** \brief Library level actually applied: request lines only at debug/trace,
 *  failures (level 1) always. */
int lib_level() {
    switch (spdlog::get_level()) {
    case spdlog::level::trace:
        return 5;
    case spdlog::level::debug:
        return 4;
    case spdlog::level::err:
    case spdlog::level::critical:
        return 1;
    case spdlog::level::off:
        return 0;
    default:
        return 2;
    }
}

/** \brief Library lines land in the host logger, same sink as the daemon. */
void log_sink(int level, const char* line, void*) {
    static constexpr spdlog::level::level_enum kMap[] = {spdlog::level::off,   spdlog::level::err,
                                                        spdlog::level::warn,  spdlog::level::info,
                                                        spdlog::level::debug, spdlog::level::trace};
    const int idx = level < 0 ? 0 : (level > 5 ? 5 : level);
    spdlog::log(kMap[idx], "[fetch] {}", line == nullptr ? "" : line);
}

void load_library() {
    if (g_lib_path.empty()) {
        return;
    }
    void* h = dlopen(g_lib_path.c_str(), RTLD_NOW | RTLD_LOCAL); // no dlclose: process lifetime
    if (h == nullptr) {
        const char* why = dlerror();
        spdlog::error("[fetch] engine: dlopen {} failed: {}", g_lib_path, why == nullptr ? "?" : why);
        return;
    }
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): POSIX dlsym ABI
    g_api.client_new = reinterpret_cast<IsekaiNew>(dlsym(h, "isekai_client_new"));
    g_api.destroy = reinterpret_cast<IsekaiFree>(dlsym(h, "isekai_free"));
    g_api.request = reinterpret_cast<IsekaiRequest>(dlsym(h, "isekai_request_opts"));
    g_api.canonical = reinterpret_cast<IsekaiCanonical>(dlsym(h, "isekai_profile_canonical"));
    g_api.profiles = reinterpret_cast<IsekaiProfiles>(dlsym(h, "isekai_profiles"));
    g_api.rci_profiles = reinterpret_cast<IsekaiRciProfiles>(dlsym(h, "isekai_rci_profiles"));
    g_api.last_error = reinterpret_cast<IsekaiLastError>(dlsym(h, "isekai_last_error"));
    g_api.free_str = reinterpret_cast<IsekaiFreeStr>(dlsym(h, "isekai_free_str"));
    g_api.free_bytes = reinterpret_cast<IsekaiFreeBytes>(dlsym(h, "isekai_free_bytes"));
    g_api.set_level = reinterpret_cast<IsekaiSetLevel>(dlsym(h, "isekai_set_log_level"));
    g_api.set_sink = reinterpret_cast<IsekaiSetSink>(dlsym(h, "isekai_set_log_sink"));
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    if (g_api.client_new == nullptr || g_api.destroy == nullptr || g_api.request == nullptr ||
        g_api.last_error == nullptr || g_api.free_str == nullptr || g_api.free_bytes == nullptr) {
        spdlog::error("[fetch] engine: {} is missing a required symbol", g_lib_path);
        g_api = {};
        return;
    }
    if (g_api.set_sink != nullptr) {
        g_api.set_sink(&log_sink, nullptr);
    }
    if (g_api.set_level != nullptr) {
        g_api.set_level(lib_level());
    }
    max_chrome(g_engine); // learn the configured engine's ceiling once at load
}

std::string take_error() {
    char* p = g_api.last_error != nullptr ? g_api.last_error() : nullptr;
    if (p == nullptr) {
        return g_engine + ": unknown transport error";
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
    const std::vector<Cookie> jar = read_jar(jar_path); // hits keep pointers into it
    std::vector<const Cookie*> hits;
    for (const auto& c : jar) {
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
std::map<std::string, Client> g_clients; // engine + profile + jar (+ proxy on rci)

/** \brief rci takes proxy/timeout at construction, so its options ride the client
 *  key; wreq and curl take them per request. */
std::string client_options(const std::string& proxy) {
    // ponytail: the proxy is not JSON-escaped; add when a proxy URL carries a quote.
    // ponytail: rci's client_new with timeout_ms breaks its TLS fingerprint on
    // Cloudflare paths (mangago Connect failures); rci defaults to 30s anyway.
    if (!proxy.empty()) {
        return "{\"proxy\":\"" + proxy + "\"}";
    }
    return "{}";
}

/** \brief Proxy and timeout are per request on wreq and curl, so there a client is
 *  shared by engine, profile and jar alone; rci needs them at construction. */
void* client_for(const std::string& engine, const std::string& profile, const std::string& jar, const std::string& proxy) {
    const int eng = engine_number(engine);
    const std::string key = engine + '\x1f' + profile + '\x1f' + jar + '\x1f' + (eng == 3 ? proxy : std::string{});
    const std::scoped_lock lock(g_clients_mu);
    if (const auto it = g_clients.find(key); it != g_clients.end()) {
        return it->second.handle;
    }
    const std::string opts = eng == 3 ? client_options(proxy) : std::string{};
    void* h = g_api.client_new(engine.c_str(), eng == 2 || profile.empty() ? nullptr : profile.c_str(),
                               opts.empty() ? nullptr : opts.c_str(), nullptr);
    if (h == nullptr) {
        spdlog::warn("[fetch] {}: client('{}') failed: {}", engine, profile, take_error());
        return nullptr;
    }
    spdlog::debug("[fetch] {}: new client profile='{}' jar='{}'", engine, profile, jar);
    g_clients.emplace(key, Client{h});
    return h;
}

} // namespace

void configure_engine(std::string lib_path, std::string engine) {
    g_lib_path = std::move(lib_path);
    if (engine.empty()) {
        return;
    }
    // An unknown engine keeps the wreq default rather than failing boot.
    if (engine != "wreq" && engine != "curl" && engine != "rci") {
        spdlog::warn("[fetch] engine '{}' is not available, running wreq", engine);
        return;
    }
    g_engine = std::move(engine);
    if (g_api.profiles != nullptr) { // already loaded: the ceiling belongs to the new engine
        g_max_chrome_by_engine.clear();
        max_chrome(g_engine);
    }
}

std::string_view engine_id() { return g_engine; }

std::string resolve_profile(std::string_view profile, std::string_view engine) {
    std::call_once(g_load_once, load_library);
    const std::string_view eng_id = engine.empty() ? std::string_view(g_engine) : engine;
    const int eng = engine_number(eng_id);
    if (eng == 2) {
        return {}; // system libcurl has no emulation profiles
    }
    const std::string fallback = default_profile(eng_id);
    if (profile.empty()) {
        return fallback;
    }
    // A pin newer than this engine (manifest chrome150 on wreq) takes the
    // default directly; asking the resolver would log an ERROR for a name the
    // engine never had.
    const int ceiling = max_chrome(eng_id);
    if (ceiling > 0 && chrome_pin(profile) > ceiling) {
        return fallback;
    }
    const std::string name(profile);
    if (g_api.canonical != nullptr) {
        if (char* p = g_api.canonical(name.c_str(), eng)) {
            std::string canonical(p);
            g_api.free_str(p);
            return canonical;
        }
    }
    // Names the library cannot place: legacy curl-impersonate spellings (ff153,
    // tor145) land on their family's newest profile, everything else on the default.
    std::string low = name;
    std::ranges::transform(low, low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (low.starts_with("ff") || low.starts_with("tor")) {
        if (g_api.canonical != nullptr) {
            if (char* p = g_api.canonical("firefox147", eng)) {
                std::string canonical(p);
                g_api.free_str(p);
                return canonical;
            }
        }
        return "firefox147";
    }
    return fallback;
}

Result engine_fetch(const Request& req, std::string_view profile, const std::string& proxy) {
    std::call_once(g_load_once, load_library);
    if (g_lib_path.empty()) {
        return error_result("fetch_lib is not set (no HTTP engine configured)");
    }
    if (g_api.request == nullptr) {
        return error_result("fetch engine failed to load: " + g_lib_path);
    }

    // Per-plugin pin (manifest/config.json): the request names its engine, an
    // unknown name warns once per call and keeps the configured engine.
    std::string engine = g_engine;
    if (!req.engine.empty() && req.engine != g_engine) {
        if (req.engine == "wreq" || req.engine == "curl" || req.engine == "rci") {
            engine = req.engine;
        } else {
            spdlog::warn("[fetch] plugin engine '{}' is not available, running {}", req.engine, g_engine);
        }
    }
    const int eng = engine_number(engine);
    // plain = no emulation; a per-plugin tls_profile pin wins over the caller profile.
    std::string emulation;
    if (!req.plain && eng != 2) {
        const std::string_view want = req.tls_profile.empty() ? profile : std::string_view(req.tls_profile);
        emulation = resolve_profile(want, engine);
        if (emulation != want) {
            spdlog::debug("[fetch] {}: profile '{}' -> '{}'", engine, want, emulation);
        }
    }
    void* client = client_for(engine, emulation, req.cookie_jar, proxy);
    if (client == nullptr) {
        return error_result(engine + " client unavailable for profile '" + emulation + "'");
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
        return error_result("fetch: headers encode failed");
    }

    const std::string method = req.method.empty() ? "GET" : req.method;
    IsekaiOpts opts{proxy.empty() ? nullptr : proxy.c_str(), req.timeout_ms > 0 ? req.timeout_ms : 30000, 0};
    // rci: proxy/timeout are construction-time (client_options), so a non-NULL
    // per-request opts is an error on that engine.
    const IsekaiOpts* opts_ptr = eng == 3 ? nullptr : &opts;
    IsekaiResponse resp{};

    Result out;
    for (int attempt = 0;; ++attempt) {
        resp = {};
        const int rc = g_api.request(client, method.c_str(), req.url.c_str(), headers_json.c_str(), req.body.data(),
                                     req.body.size(), opts_ptr, &resp);
        if (rc == 0) {
            break;
        }
        out.error = take_error();
        // Keep-alive makes this rare; one retry on an idempotent request.
        if (req.no_retry || attempt >= 1 || method != "GET") {
            return out;
        }
    }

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
