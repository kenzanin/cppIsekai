// C++ consumer example for libwreq_ffi.so.
// Build: g++ -std=c++17 -O2 example.cpp -L. -lwreq_ffi -Wl,-rpath,'$ORIGIN'
#include "wreq.h"
#include <cstdio>
#include <cstring>

static void dump(const char *label, const WiResponse &r) {
    std::printf("%s: status=%lld bytes=%zu url=%s\n",
                label, r.status, r.body_len, r.url ? r.url : "(null)");
}

int main() {
    // Two browser fingerprints in one process (curl-impersonate would crash here).
    WiClient *chrome = wi_new("chrome_131");
    WiClient *ff = wi_new("firefox_147");
    if (!chrome || !ff) {
        char *e = wi_last_error();
        std::fprintf(stderr, "wi_new: %s\n", e ? e : "?");
        wi_free_str(e);
        return 1;
    }

    WiResponse r{};
    if (wi_request(chrome, "GET", "https://httpbin.org/user-agent", nullptr, nullptr, 0, &r) == 0)
        dump("wreq/chrome", r);
    else
        std::printf("wreq unavailable (offline?): %s\n", wi_last_error());

    // Same call, native libcurl backend, no impersonation. Fallback for hosts
    // that reject wreq. Binary-safe: r.body_len counts interior NULs.
    WiResponse curl{};
    if (wi_curl("GET", "https://httpbin.org/user-agent", nullptr, nullptr, 0, &curl) == 0)
        dump("curl/native", curl);
    else
        std::printf("curl failed: %s\n", wi_last_error());

    // Cookie jar: shared across profiles + durable dump with origin URL.
    wi_cookie_add(chrome, "sid=xyz; Path=/; Domain=example.com", "https://www.example.com/");
    WiClient *ff_shared = wi_new_with_jar("firefox_147", chrome);
    char *shared_hdr = ff_shared ? wi_cookie_header(ff_shared, "https://www.example.com/") : nullptr;
    std::printf("shared jar: %s\n", shared_hdr ? shared_hdr : "(none)");
    wi_free_str(shared_hdr);

    // Per-request proxy + timeout: NULL opts keeps client defaults.
    WiOpts opts{};
    opts.timeout_ms = 5000;
    opts.connect_timeout_ms = 2000;
    WiResponse tuned{};
    if (wi_request_opts(chrome, "GET", "https://httpbin.org/user-agent",
                        nullptr, nullptr, 0, &opts, &tuned) == 0)
        dump("wreq opts", tuned);
    wi_free_bytes((unsigned char *)tuned.body, tuned.body_len + 1);
    wi_free_str(tuned.headers); wi_free_str(tuned.set_cookie); wi_free_str(tuned.url);

    char *jar = wi_cookies_dump_pairs(chrome);
    std::printf("jar: %s\n", jar ? jar : "(null)");
    if (jar && std::strstr(jar, "sid=xyz"))
        wi_cookie_add(ff, "sid=xyz; Path=/; Domain=example.com", "https://www.example.com/");
    wi_free_str(jar);

    // MessagePack bridge (JSON text <-> bytes).
    size_t n = 0;
    unsigned char *mp = wi_msgpack_from_json("{\"ok\":true,\"n\":42}", &n);
    if (mp) {
        char *back = wi_msgpack_to_json(mp, n);
        std::printf("msgpack: %zu bytes -> %s\n", n, back ? back : "(null)");
        wi_free_str(back);
        wi_free_bytes(mp, n);
    }

    // Free every returned buffer. body uses body_len + 1 (trailing NUL).
    wi_free_bytes((unsigned char *)r.body, r.body_len + 1);
    wi_free_str(r.headers); wi_free_str(r.set_cookie); wi_free_str(r.url);
    wi_free_bytes((unsigned char *)curl.body, curl.body_len + 1);
    wi_free_str(curl.headers); wi_free_str(curl.set_cookie); wi_free_str(curl.url);
    wi_free(chrome); wi_free(ff); wi_free(ff_shared);
    return 0;
}
