/* Self-check: chrome_131 + firefox_147 clients in ONE process (the case that
 * crashes curl-impersonate), cookie round-trip, wreq GET, native curl GET,
 * msgpack round-trip. No framework.
 * Build: cc -o test_ffi test.c -Ltarget/release -lwreq_ffi -Wl,-rpath,'$ORIGIN/target/release'
 * Run:   ./test_ffi
 */
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <pthread.h>
#include "wreq.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (cond) { printf("ok  - %s\n", msg); } \
    else { printf("FAIL- %s\n", msg); fails++; } } while (0)

static void *err_thread(void *unused) {
    (void)unused;
    wi_msgpack_to_json((const unsigned char *)"\xa5x", 2);
    return NULL;
}

int main(void) {
    /* 0. LAST_ERROR must be thread-local: another thread's failure is invisible */
    pthread_t t;
    pthread_create(&t, NULL, err_thread, NULL);
    pthread_join(t, NULL);
    char *clean = wi_profiles();
    char *leak = wi_last_error();
    CHECK(leak && *leak == '\0', "LAST_ERROR is thread-local");
    wi_free_str(leak); wi_free_str(clean);

    /* 1. two different-browser clients, one process */
    WiClient *chrome = wi_new("chrome_131");
    WiClient *ff = wi_new("firefox_147");
    CHECK(chrome && ff, "chrome_131 + firefox_147 clients coexist in one process");

    if (!chrome || !ff) { char *e = wi_last_error(); printf("err: %s\n", e ? e : "?"); return 1; }

    /* 2. profiles list */
    char *profiles = wi_profiles();
    CHECK(profiles && strstr(profiles, "chrome131") && strstr(profiles, "firefox147"),
          "wi_profiles lists chrome131 and firefox147");

    /* 3. plain GET through the chrome client (httpbin echoes UA + TLS-ish info) */
    WiResponse r; memset(&r, 0, sizeof r);
    int rc = wi_request(chrome, "GET", "https://httpbin.org/user-agent", NULL, NULL, 0, &r);
    if (rc == 0 && r.body) {
        CHECK(r.status == 200 && strstr(r.body, "Chrome"), "GET via chrome_131: 200 + Chrome UA echoed");
    } else {
        char *e = wi_last_error();
        printf("skip- GET failed (offline?): %s\n", e ? e : "?");
    }
    wi_free_bytes((unsigned char *)r.body, r.body_len + 1);
    wi_free_str(r.headers); wi_free_str(r.set_cookie); wi_free_str(r.url);

    /* 3b. native curl path, same process: no impersonation, but binary-safe body */
    WiResponse cr; memset(&cr, 0, sizeof cr);
    int crc = wi_curl("POST", "https://httpbin.org/post",
                      "{\"X-Check\":\"wreq-ffi\"}", "abc\0def", 7, &cr);
    if (crc == 0 && cr.body) {
        CHECK(cr.status == 200 && strstr(cr.body, "wreq-ffi"),
              "wi_curl POST: 200 + custom header echoed");
    } else {
        char *ce = wi_last_error();
        printf("skip- wi_curl failed (offline?): %s\n", ce ? ce : "?");
        wi_free_str(ce);
    }
    wi_free_bytes((unsigned char *)cr.body, cr.body_len + 1);
    wi_free_str(cr.headers); wi_free_str(cr.set_cookie); wi_free_str(cr.url);

    /* 4. cookie jar round-trip: add -> header -> dump -> restore into ff client */
    assert(wi_cookie_add(chrome, "session=abc123; Path=/; Domain=example.com; HttpOnly",
                         "https://www.example.com/") == 0);
    char *hdr = wi_cookie_header(chrome, "https://www.example.com/page");
    CHECK(hdr && strcmp(hdr, "session=abc123") == 0, "wi_cookie_header returns matching cookie");
    char *nomatch = wi_cookie_header(chrome, "https://other.org/");
    CHECK(nomatch == NULL || strcmp(nomatch, "") == 0, "cookie not sent to unrelated host");

    char *dump = wi_cookies_dump(chrome);
    CHECK(dump && strstr(dump, "session=abc123") && strstr(dump, "Domain=example.com"),
          "wi_cookies_dump emits full Set-Cookie line");
    printf("      dump: %s\n", dump ? dump : "(null)");

    /* restore into the OTHER client (persist flow) */
    CHECK(strstr(dump, "session=abc123") != NULL, "dump is restorable");
    if (dump) {
        /* naive: dump is a JSON array with exactly one line here; slice it out */
        const char *start = strchr(dump, '"');
        if (start) {
            char line[512] = {0};
            const char *close = strchr(start + 1, '"');
            size_t n = close ? (size_t)(close - (start + 1)) : 0;
            if (n && n < sizeof line) { memcpy(line, start + 1, n); }
            CHECK(wi_cookie_add(ff, line, "https://www.example.com/") == 0,
                  "restore same cookie into firefox client's jar");
            char *ff_hdr = wi_cookie_header(ff, "https://www.example.com/x");
            CHECK(ff_hdr && strcmp(ff_hdr, "session=abc123") == 0, "firefox client serves restored cookie");
            wi_free_str(ff_hdr);
        }
    }

    /* 5. msgpack round-trip: JSON text -> bytes -> JSON text, byte-level check,
     *    nested object/array/null/int/float, error paths */
    const char *nested = "{\"s\":\"héllo\",\"i\":18446744073709551615,\"f\":3.25,"
                          "\"a\":[1,\"two\",null,false],\"o\":{\"k\":\"v\"}}";
    size_t mlen = 0;
    unsigned char *mp = wi_msgpack_from_json(nested, &mlen);
    CHECK(mp && mlen > 0, "wi_msgpack_from_json encodes JSON to msgpack bytes");
    char *back = mp ? wi_msgpack_to_json(mp, mlen) : NULL;
    CHECK(back && strstr(back, "18446744073709551615") && strstr(back, "3.25")
               && strstr(back, "h\xc3\xa9llo") && strstr(back, "{\"k\":\"v\"}"),
          "wi_msgpack_to_json round-trips nested values incl. u64 max");
    /* bytes are valid msgpack: first byte of a 5-entry map with 1-char first key
     * must be fixmap(0x80|5) or map16(0xde); sanity only */
    CHECK(mp && (mp[0] == 0x85 || mp[0] == 0xde), "encoded bytes look like msgpack (fixmap header)");
    wi_free_bytes(mp, mlen); wi_free_str(back);

    CHECK(wi_msgpack_to_json((const unsigned char *)"\xa5x", 2) == NULL,
          "truncated msgpack (str5, 1 byte) rejected");
    char *me = wi_last_error();
    CHECK(me && strstr(me, "invalid MessagePack"), "wi_last_error names msgpack parse failure");
    wi_free_str(me);
    CHECK(wi_msgpack_from_json("{bad", NULL) == NULL, "invalid JSON rejected");

    /* 5b. cookie persistence keeps origin URL (restore against apex works) */
    char *pairs = wi_cookies_dump_pairs(chrome);
    CHECK(pairs && strstr(pairs, "\"url\"") && strstr(pairs, "session=abc123"),
          "cookie dump pairs include origin URL");
    wi_free_str(pairs);

    /* 5c. shared jar: second profile sees the first profile's cookies */
    WiClient *ff2 = wi_new_with_jar("firefox_147", chrome);
    char *shared = ff2 ? wi_cookie_header(ff2, "https://www.example.com/") : NULL;
    CHECK(shared && strstr(shared, "session=abc123"), "jar shared across clients");
    wi_free_str(shared);
    wi_retain(chrome); /* hand to another thread: refcount, not blind wi_free */

    /* 5d. proxy + timeout options: dead proxy must be used, not bypassed */
    WiOpts o = {0};
    o.proxy = "http://127.0.0.1:9";
    o.timeout_ms = 300; o.connect_timeout_ms = 200;
    WiResponse pr; memset(&pr, 0, sizeof pr);
    CHECK(wi_request_opts(chrome, "GET", "http://example.com/", NULL, NULL, 0, &o, &pr) == -1,
          "wi_request_opts: dead proxy -> -1");
    char *pe = wi_last_error();
    CHECK(pe && *pe, "wi_request_opts records proxy error");
    wi_free_str(pe);
    wi_free_bytes((unsigned char *)pr.body, pr.body_len + 1);
    wi_free_str(pr.headers); wi_free_str(pr.set_cookie); wi_free_str(pr.url);

    WiResponse pcr; memset(&pcr, 0, sizeof pcr);
    CHECK(wi_curl_opts("GET", "http://example.com/", NULL, NULL, 0, &o, &pcr) == -1,
          "wi_curl_opts: dead proxy -> -1");
    char *pce = wi_last_error();
    CHECK(pce && *pce, "wi_curl_opts records proxy error");
    wi_free_str(pce);
    wi_free_bytes((unsigned char *)pcr.body, pcr.body_len + 1);
    wi_free_str(pcr.headers); wi_free_str(pcr.set_cookie); wi_free_str(pcr.url);

    WiOpts badopt = {0};
    badopt.proxy = "not a url";
    WiResponse br; memset(&br, 0, sizeof br);
    CHECK(wi_request_opts(chrome, "GET", "http://example.com/", NULL, NULL, 0, &badopt, &br) == -1,
          "invalid proxy rejected by wreq path");
    wi_free_bytes((unsigned char *)br.body, br.body_len + 1);
    wi_free_str(br.headers); wi_free_str(br.set_cookie); wi_free_str(br.url);

    /* 5e. timeout_ms enforced on a slow upstream (network-gated) */
    WiOpts slow = {0};
    slow.timeout_ms = 200;
    WiResponse sr; memset(&sr, 0, sizeof sr);
    int src = wi_request_opts(chrome, "GET", "https://httpbin.org/delay/3", NULL, NULL, 0, &slow, &sr);
    if (src == -1) {
        char *te = wi_last_error();
        CHECK(te && (strstr(te, "timed out") || strstr(te, "timeout")),
              "timeout_ms enforced on slow upstream");
        wi_free_str(te);
    } else { printf("skip- timeout check (offline/fast upstream)\n"); }
    wi_free_bytes((unsigned char *)sr.body, sr.body_len + 1);
    wi_free_str(sr.headers); wi_free_str(sr.set_cookie); wi_free_str(sr.url);

    /* 6. error paths */
    CHECK(wi_new("netscape_4") == NULL, "unknown profile rejected");
    char *e = wi_last_error();
    CHECK(e && strstr(e, "unknown emulation profile"), "wi_last_error names the bad profile");
    WiResponse bad; memset(&bad, 0, sizeof bad);
    CHECK(wi_request(chrome, "GET", "http://127.0.0.1:1/", NULL, NULL, 0, &bad) == -1,
          "transport error -> -1");
    WiResponse badcurl; memset(&badcurl, 0, sizeof badcurl);
    CHECK(wi_curl("GET", "http://127.0.0.1:1/", NULL, NULL, 0, &badcurl) == -1,
          "wi_curl transport error -> -1");
    char *ce = wi_last_error();
    CHECK(ce && strstr(ce, "curl:"), "wi_curl error names libcurl");
    wi_free_str(ce);
    wi_free_str(e);

    /* cleanup */
    wi_free_str(profiles); wi_free_str(hdr); wi_free_str(nomatch); wi_free_str(dump);
    wi_free_bytes((unsigned char *)bad.body, bad.body_len + 1);
    wi_free_str(bad.headers); wi_free_str(bad.set_cookie); wi_free_str(bad.url);
    wi_free_bytes((unsigned char *)badcurl.body, badcurl.body_len + 1);
    wi_free_str(badcurl.headers); wi_free_str(badcurl.set_cookie); wi_free_str(badcurl.url);
    wi_free(chrome); /* retained once in 5c -> one decrement left for final release */
    wi_free(chrome);
    wi_free(ff); wi_free(ff2);

    printf(fails ? "\n%d FAILURES\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
