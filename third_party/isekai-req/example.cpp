// C++ consumer example for libisekai_req.so.
// Build: g++ -std=c++17 -O2 example.cpp -L. -lisekai_req -Wl,-rpath,'$ORIGIN' -lfmt
#include "isekai_req.h"
#include <cstdio>
#include <cstring>

#if __has_include(<spdlog/spdlog.h>)
#define SPDLOG_HEADER_ONLY
#include <spdlog/spdlog.h>
#define ISEKAI_HAVE_SPDLOG 1
#endif

static void dump(const char *label, const IsekaiResponse &r) {
    std::printf("%s: status=%lld bytes=%zu url=%s\n",
                label, r.status, r.body_len, r.url ? r.url : "(null)");
}

// Host log sink: every isekai line lands in the host logger instead of stderr.
// Level is ISEKAI_LOG_*; the line has no timestamp/level prefix (spdlog adds it).
static void log_to_host(int level, const char *line, void *user) {
    (void)user;
#ifdef ISEKAI_HAVE_SPDLOG
    static const spdlog::level::level_enum map[6] = {
        spdlog::level::off, spdlog::level::err, spdlog::level::warn,
        spdlog::level::info, spdlog::level::debug, spdlog::level::trace};
    spdlog::log(map[level], "[isekai] {}", line);
#else
    std::fprintf(stderr, "[isekai %d] %s\n", level, line);
#endif
}

// Create a client from any spelling: the library canonicalizes it (or tells you
// which names that engine actually has).
static IsekaiClient *make(const char *name, IsekaiClient *jar = nullptr) {
    char *canon = isekai_profile_canonical(name, 1);
    if (!canon) {
        std::fprintf(stderr, "profile %s: %s\n", name, isekai_last_error());
        return nullptr;
    }
    IsekaiClient *c = isekai_new_with_jar(canon, jar);
    std::printf("profile %-14s -> %s\n", name, canon);
    isekai_free_str(canon);
    return c;
}

int main() {
    // Leveled log into spdlog (or stderr): ISEKAI_LOG=info in the env, or this call.
    isekai_set_log_level(ISEKAI_LOG_INFO);
    isekai_set_log_sink(log_to_host, nullptr); /* nullptr fn = back to stderr */

    // Two browser fingerprints in one process (curl-impersonate would crash here).
    IsekaiClient *chrome = make("Chrome 131");
    IsekaiClient *ff = make("firefox-147");
    if (!chrome || !ff) {
        char *e = isekai_last_error();
        std::fprintf(stderr, "isekai_new: %s\n", e ? e : "?");
        isekai_free_str(e);
        return 1;
    }

    IsekaiResponse r{};
    if (isekai_request(chrome, "GET", "https://httpbin.org/user-agent", nullptr, nullptr, 0, &r) == 0)
        dump("wreq/chrome", r);
    else
        std::printf("wreq unavailable (offline?): %s\n", isekai_last_error());

    // Same call, native libcurl backend, no impersonation. Fallback for hosts
    // that reject wreq. Binary-safe: r.body_len counts interior NULs.
    IsekaiResponse curl{};
    if (isekai_curl("GET", "https://httpbin.org/user-agent", nullptr, nullptr, 0, &curl) == 0)
        dump("curl/native", curl);
    else
        std::printf("curl failed: %s\n", isekai_last_error());

    // Engine 3: rust-curl-impersonate, a second BoringSSL stack dlopen'd from
    // librust_curl_impersonate_ffi.so (Cargo forbids two links="boringssl", so
    // it cannot be linked in). Shares chrome's cookie jar; call it with the
    // same isekai_request(). Their profile names differ (chrome150, not chrome_131).
    char *rci_state = isekai_rci_status();
    std::printf("engine 3: %s\n", rci_state ? rci_state : "(null)");
    isekai_free_str(rci_state);
    IsekaiClient *rci = nullptr;
    char *rci_profile = isekai_profile_canonical("chrome150", 3);
    if (rci_profile)
        rci = isekai_rci_new(rci_profile, nullptr, chrome);
    isekai_free_str(rci_profile);
    if (rci) {
        IsekaiResponse r3{};
        if (isekai_request(rci, "GET", "https://httpbin.org/user-agent", nullptr, nullptr, 0, &r3) == 0)
            dump("rci/chrome150", r3);
        else
            std::printf("engine 3 failed: %s\n", isekai_last_error());
        isekai_free_bytes((unsigned char *)r3.body, r3.body_len + 1);
        isekai_free_str(r3.headers); isekai_free_str(r3.set_cookie); isekai_free_str(r3.url);
    } else {
        std::printf("engine 3 unavailable: %s\n", isekai_last_error());
    }

    // ONE entry point for all three engines: the engine can come from config, so
    // the call site does not branch. isekai_engine() reports what a handle runs.
    const struct { const char *engine, *profile; } entries[] = {
        {ISEKAI_ENGINE_WREQ, "Chrome 131"},
        {ISEKAI_ENGINE_CURL, nullptr},   // no TLS profile: real curl fingerprint
        {ISEKAI_ENGINE_RCI,  "chrome150"},
    };
    for (const auto &e : entries) {
        IsekaiClient *c = isekai_client_new(e.engine, e.profile, nullptr, chrome);
        char *name = c ? isekai_engine(c) : nullptr;
        char *why = c ? nullptr : isekai_last_error();
        std::printf("client_new(%-4s) -> %s\n", e.engine, name ? name : (why ? why : "?"));
        isekai_free_str(name); isekai_free_str(why);
        if (!c) continue;
        IsekaiResponse u{};
        if (isekai_request(c, "GET", "https://httpbin.org/user-agent", nullptr, nullptr, 0, &u) == 0)
            dump(e.engine, u);
        else
            std::printf("  %s failed: %s\n", e.engine, isekai_last_error());
        isekai_free_bytes((unsigned char *)u.body, u.body_len + 1);
        isekai_free_str(u.headers); isekai_free_str(u.set_cookie); isekai_free_str(u.url);
        isekai_free(c);
    }

    // Cookie jar: shared across profiles + durable dump with origin URL.
    isekai_cookie_add(chrome, "sid=xyz; Path=/; Domain=example.com", "https://www.example.com/");
    IsekaiClient *ff_shared = isekai_new_with_jar("firefox147", chrome);
    char *shared_hdr = ff_shared ? isekai_cookie_header(ff_shared, "https://www.example.com/") : nullptr;
    std::printf("shared jar: %s\n", shared_hdr ? shared_hdr : "(none)");
    isekai_free_str(shared_hdr);

    // Per-request proxy + timeout: NULL opts keeps client defaults.
    IsekaiOpts opts{};
    opts.timeout_ms = 5000;
    opts.connect_timeout_ms = 2000;
    IsekaiResponse tuned{};
    if (isekai_request_opts(chrome, "GET", "https://httpbin.org/user-agent",
                        nullptr, nullptr, 0, &opts, &tuned) == 0)
        dump("wreq opts", tuned);
    isekai_free_bytes((unsigned char *)tuned.body, tuned.body_len + 1);
    isekai_free_str(tuned.headers); isekai_free_str(tuned.set_cookie); isekai_free_str(tuned.url);

    char *jar = isekai_cookies_dump_pairs(chrome);
    std::printf("jar: %s\n", jar ? jar : "(null)");
    if (jar && std::strstr(jar, "sid=xyz"))
        isekai_cookie_add(ff, "sid=xyz; Path=/; Domain=example.com", "https://www.example.com/");
    isekai_free_str(jar);

    // MessagePack bridge (JSON text <-> bytes).
    size_t n = 0;
    unsigned char *mp = isekai_msgpack_from_json("{\"ok\":true,\"n\":42}", &n);
    if (mp) {
        char *back = isekai_msgpack_to_json(mp, n);
        std::printf("msgpack: %zu bytes -> %s\n", n, back ? back : "(null)");
        isekai_free_str(back);
        isekai_free_bytes(mp, n);
    }

    // Free every returned buffer. body uses body_len + 1 (trailing NUL).
    isekai_free_bytes((unsigned char *)r.body, r.body_len + 1);
    isekai_free_str(r.headers); isekai_free_str(r.set_cookie); isekai_free_str(r.url);
    isekai_free_bytes((unsigned char *)curl.body, curl.body_len + 1);
    isekai_free_str(curl.headers); isekai_free_str(curl.set_cookie); isekai_free_str(curl.url);
    isekai_free(chrome); isekai_free(ff); isekai_free(ff_shared); isekai_free(rci);
    return 0;
}
