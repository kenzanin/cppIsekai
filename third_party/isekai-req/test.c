/* Self-check: chrome_131 + firefox_147 clients in ONE process (the case that
 * crashes curl-impersonate), cookie round-trip, wreq GET, native curl GET,
 * msgpack round-trip. No framework.
 * Build: cc -o test_ffi test.c -Ltarget/release -lisekai_req -Wl,-rpath,'$ORIGIN/target/release'
 * Run:   ./test_ffi
 */
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <pthread.h>
#include <stdlib.h>
#include <unistd.h>
#include "isekai_req.h"

static int fails = 0;
#define CHECK(cond, msg) do { if (cond) { printf("ok  - %s\n", msg); } \
    else { printf("FAIL- %s\n", msg); fails++; } } while (0)

static void *err_thread(void *unused) {
    (void)unused;
    isekai_msgpack_to_json((const unsigned char *)"\xa5x", 2);
    return NULL;
}

/* Host log sink (stand-in for spdlog): records count + level range + last line. */
static int sink_lines, sink_min = 99, sink_max = -1;
static char sink_last[512];
static void log_sink(int level, const char *line, void *user) {
    (void)user;
    sink_lines++;
    if (level < sink_min) sink_min = level;
    if (level > sink_max) sink_max = level;
    snprintf(sink_last, sizeof sink_last, "%s", line);
}

int main(void) {
    /* 0. LAST_ERROR must be thread-local: another thread's failure is invisible */
    pthread_t t;
    pthread_create(&t, NULL, err_thread, NULL);
    pthread_join(t, NULL);
    char *clean = isekai_profiles();
    char *leak = isekai_last_error();
    CHECK(leak && *leak == '\0', "LAST_ERROR is thread-local");
    isekai_free_str(leak); isekai_free_str(clean);

    /* 1. two different-browser clients, one process */
    IsekaiClient *chrome = isekai_new("chrome_131");
    IsekaiClient *ff = isekai_new("firefox_147");
    CHECK(chrome && ff, "chrome_131 + firefox_147 clients coexist in one process");

    if (!chrome || !ff) { char *e = isekai_last_error(); printf("err: %s\n", e ? e : "?"); return 1; }

    /* 2. profiles list */
    char *profiles = isekai_profiles();
    CHECK(profiles && strstr(profiles, "chrome131") && strstr(profiles, "firefox147"),
          "isekai_profiles lists chrome131 and firefox147");

    /* 3. plain GET through the chrome client (httpbin echoes UA + TLS-ish info) */
    IsekaiResponse r; memset(&r, 0, sizeof r);
    int rc = isekai_request(chrome, "GET", "https://httpbin.org/user-agent", NULL, NULL, 0, &r);
    if (rc == 0 && r.body) {
        CHECK(r.status == 200 && strstr(r.body, "Chrome"), "GET via chrome_131: 200 + Chrome UA echoed");
    } else {
        char *e = isekai_last_error();
        printf("skip- GET failed (offline?): %s\n", e ? e : "?");
    }
    isekai_free_bytes((unsigned char *)r.body, r.body_len + 1);
    isekai_free_str(r.headers); isekai_free_str(r.set_cookie); isekai_free_str(r.url);

    /* 3b. native curl path, same process: no impersonation, but binary-safe body */
    IsekaiResponse cr; memset(&cr, 0, sizeof cr);
    int crc = isekai_curl("POST", "https://httpbin.org/post",
                      "{\"X-Check\":\"isekai-req\"}", "abc\0def", 7, &cr);
    if (crc == 0 && cr.body) {
        CHECK(cr.status == 200 && strstr(cr.body, "isekai-req"),
              "isekai_curl POST: 200 + custom header echoed");
    } else {
        char *ce = isekai_last_error();
        printf("skip- isekai_curl failed (offline?): %s\n", ce ? ce : "?");
        isekai_free_str(ce);
    }
    isekai_free_bytes((unsigned char *)cr.body, cr.body_len + 1);
    isekai_free_str(cr.headers); isekai_free_str(cr.set_cookie); isekai_free_str(cr.url);

    /* 4. cookie jar round-trip: add -> header -> dump -> restore into ff client */
    assert(isekai_cookie_add(chrome, "session=abc123; Path=/; Domain=example.com; HttpOnly",
                         "https://www.example.com/") == 0);
    char *hdr = isekai_cookie_header(chrome, "https://www.example.com/page");
    CHECK(hdr && strcmp(hdr, "session=abc123") == 0, "isekai_cookie_header returns matching cookie");
    char *nomatch = isekai_cookie_header(chrome, "https://other.org/");
    CHECK(nomatch == NULL || strcmp(nomatch, "") == 0, "cookie not sent to unrelated host");

    char *dump = isekai_cookies_dump(chrome);
    CHECK(dump && strstr(dump, "session=abc123") && strstr(dump, "Domain=example.com"),
          "isekai_cookies_dump emits full Set-Cookie line");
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
            CHECK(isekai_cookie_add(ff, line, "https://www.example.com/") == 0,
                  "restore same cookie into firefox client's jar");
            char *ff_hdr = isekai_cookie_header(ff, "https://www.example.com/x");
            CHECK(ff_hdr && strcmp(ff_hdr, "session=abc123") == 0, "firefox client serves restored cookie");
            isekai_free_str(ff_hdr);
        }
    }

    /* 5. msgpack round-trip: JSON text -> bytes -> JSON text, byte-level check,
     *    nested object/array/null/int/float, error paths */
    const char *nested = "{\"s\":\"héllo\",\"i\":18446744073709551615,\"f\":3.25,"
                          "\"a\":[1,\"two\",null,false],\"o\":{\"k\":\"v\"}}";
    size_t mlen = 0;
    unsigned char *mp = isekai_msgpack_from_json(nested, &mlen);
    CHECK(mp && mlen > 0, "isekai_msgpack_from_json encodes JSON to msgpack bytes");
    char *back = mp ? isekai_msgpack_to_json(mp, mlen) : NULL;
    CHECK(back && strstr(back, "18446744073709551615") && strstr(back, "3.25")
               && strstr(back, "h\xc3\xa9llo") && strstr(back, "{\"k\":\"v\"}"),
          "isekai_msgpack_to_json round-trips nested values incl. u64 max");
    /* bytes are valid msgpack: first byte of a 5-entry map with 1-char first key
     * must be fixmap(0x80|5) or map16(0xde); sanity only */
    CHECK(mp && (mp[0] == 0x85 || mp[0] == 0xde), "encoded bytes look like msgpack (fixmap header)");
    isekai_free_bytes(mp, mlen); isekai_free_str(back);

    CHECK(isekai_msgpack_to_json((const unsigned char *)"\xa5x", 2) == NULL,
          "truncated msgpack (str5, 1 byte) rejected");
    char *me = isekai_last_error();
    CHECK(me && strstr(me, "invalid MessagePack"), "isekai_last_error names msgpack parse failure");
    isekai_free_str(me);
    CHECK(isekai_msgpack_from_json("{bad", NULL) == NULL, "invalid JSON rejected");

    /* 5b. cookie persistence keeps origin URL (restore against apex works) */
    char *pairs = isekai_cookies_dump_pairs(chrome);
    CHECK(pairs && strstr(pairs, "\"url\"") && strstr(pairs, "session=abc123"),
          "cookie dump pairs include origin URL");
    isekai_free_str(pairs);

    /* 5c. shared jar: second profile sees the first profile's cookies */
    IsekaiClient *ff2 = isekai_new_with_jar("firefox_147", chrome);
    char *shared = ff2 ? isekai_cookie_header(ff2, "https://www.example.com/") : NULL;
    CHECK(shared && strstr(shared, "session=abc123"), "jar shared across clients");
    isekai_free_str(shared);
    isekai_retain(chrome); /* hand to another thread: refcount, not blind isekai_free */

    /* 5d. proxy + timeout options: dead proxy must be used, not bypassed */
    IsekaiOpts o = {0};
    o.proxy = "http://127.0.0.1:9";
    o.timeout_ms = 300; o.connect_timeout_ms = 200;
    IsekaiResponse pr; memset(&pr, 0, sizeof pr);
    CHECK(isekai_request_opts(chrome, "GET", "http://example.com/", NULL, NULL, 0, &o, &pr) == -1,
          "isekai_request_opts: dead proxy -> -1");
    char *pe = isekai_last_error();
    CHECK(pe && *pe, "isekai_request_opts records proxy error");
    isekai_free_str(pe);
    isekai_free_bytes((unsigned char *)pr.body, pr.body_len + 1);
    isekai_free_str(pr.headers); isekai_free_str(pr.set_cookie); isekai_free_str(pr.url);

    IsekaiResponse pcr; memset(&pcr, 0, sizeof pcr);
    CHECK(isekai_curl_opts("GET", "http://example.com/", NULL, NULL, 0, &o, &pcr) == -1,
          "isekai_curl_opts: dead proxy -> -1");
    char *pce = isekai_last_error();
    CHECK(pce && *pce, "isekai_curl_opts records proxy error");
    isekai_free_str(pce);
    isekai_free_bytes((unsigned char *)pcr.body, pcr.body_len + 1);
    isekai_free_str(pcr.headers); isekai_free_str(pcr.set_cookie); isekai_free_str(pcr.url);

    IsekaiOpts badopt = {0};
    badopt.proxy = "not a url";
    IsekaiResponse br; memset(&br, 0, sizeof br);
    CHECK(isekai_request_opts(chrome, "GET", "http://example.com/", NULL, NULL, 0, &badopt, &br) == -1,
          "invalid proxy rejected by wreq path");
    isekai_free_bytes((unsigned char *)br.body, br.body_len + 1);
    isekai_free_str(br.headers); isekai_free_str(br.set_cookie); isekai_free_str(br.url);

    /* 5e. timeout_ms enforced on a slow upstream (network-gated) */
    IsekaiOpts slow = {0};
    slow.timeout_ms = 200;
    IsekaiResponse sr; memset(&sr, 0, sizeof sr);
    int src = isekai_request_opts(chrome, "GET", "https://httpbin.org/delay/3", NULL, NULL, 0, &slow, &sr);
    if (src == -1) {
        char *te = isekai_last_error();
        CHECK(te && (strstr(te, "timed out") || strstr(te, "timeout")),
              "timeout_ms enforced on slow upstream");
        isekai_free_str(te);
    } else { printf("skip- timeout check (offline/fast upstream)\n"); }
    isekai_free_bytes((unsigned char *)sr.body, sr.body_len + 1);
    isekai_free_str(sr.headers); isekai_free_str(sr.set_cookie); isekai_free_str(sr.url);

    /* 5f. engine 3: rust-curl-impersonate, a SECOND BoringSSL stack in the same
     *     process, opened with dlopen(RTLD_LOCAL) instead of being linked in. */
    char *rstat = isekai_rci_status();
    int rci_ok = rstat && strstr(rstat, "\"loaded\":true");
    CHECK(rci_ok, "engine 3 dlopens librust_curl_impersonate_ffi.so");
    if (!rci_ok) { printf("      status: %s\n", rstat ? rstat : "(null)"); }
    isekai_free_str(rstat);

    char *rprofs = isekai_rci_profiles();
    CHECK(rprofs && strstr(rprofs, "chrome150"), "isekai_rci_profiles lists chrome150");
    isekai_free_str(rprofs);

    IsekaiClient *rci_chrome = isekai_rci_new("chrome150", NULL, chrome); /* share the jar */
    CHECK(rci_chrome != NULL, "isekai_rci_new(\"chrome150\") on the shared jar");
    if (rci_chrome) {
        char *rh = isekai_cookie_header(rci_chrome, "https://www.example.com/");
        CHECK(rh && strstr(rh, "session=abc123"), "engine 3 sees engine 1's jar");
        isekai_free_str(rh);

        IsekaiResponse rr; memset(&rr, 0, sizeof rr);
        int rrc = isekai_request(rci_chrome, "GET", "https://httpbin.org/user-agent",
                                 NULL, NULL, 0, &rr);
        if (rrc == 0 && rr.body) {
            CHECK(rr.status == 200 && strstr(rr.body, "Chrome"), "engine 3 GET: 200 + Chrome UA");
        } else {
            char *re0 = isekai_last_error();
            printf("skip- engine 3 GET failed (offline?): %s\n", re0 ? re0 : "?");
            isekai_free_str(re0);
        }
        isekai_free_bytes((unsigned char *)rr.body, rr.body_len + 1);
        isekai_free_str(rr.headers); isekai_free_str(rr.set_cookie); isekai_free_str(rr.url);

        /* Set-Cookie from engine 3 lands in the shared jar */
        IsekaiResponse sc; memset(&sc, 0, sizeof sc);
        if (isekai_request(rci_chrome, "GET", "https://httpbin.org/cookies/set?rk=eng3",
                           NULL, NULL, 0, &sc) == 0) {
            char *ch = isekai_cookie_header(chrome, "https://httpbin.org/x");
            CHECK(ch && strstr(ch, "rk=eng3"), "engine 3 Set-Cookie reaches engine 1's jar");
            isekai_free_str(ch);
        } else { printf("skip- engine 3 cookie write-back (offline?)\n"); }
        isekai_free_bytes((unsigned char *)sc.body, sc.body_len + 1);
        isekai_free_str(sc.headers); isekai_free_str(sc.set_cookie); isekai_free_str(sc.url);

        /* their ABI takes proxy/timeout at construction only */
        IsekaiOpts ro = {0};
        ro.proxy = "http://127.0.0.1:9";
        IsekaiResponse rp; memset(&rp, 0, sizeof rp);
        CHECK(isekai_request_opts(rci_chrome, "GET", "http://example.com/", NULL, NULL, 0, &ro, &rp) == -1,
              "engine 3 rejects per-request proxy (client-level)");
        char *re = isekai_last_error();
        CHECK(re && strstr(re, "client-level"), "error names the client-level limit");
        isekai_free_str(re);

        /* a dead proxy given at construction must be used, not bypassed */
        IsekaiClient *rci_prox = isekai_rci_new("chrome150", "{\"proxy\":\"http://127.0.0.1:9\"}", NULL);
        IsekaiResponse rpx; memset(&rpx, 0, sizeof rpx);
        CHECK(rci_prox && isekai_request(rci_prox, "GET", "http://example.com/", NULL, NULL, 0, &rpx) == -1,
              "engine 3 honours client-level proxy (dead proxy -> -1)");
        isekai_free_str(rpx.headers); isekai_free_str(rpx.set_cookie); isekai_free_str(rpx.url);
        isekai_free(rci_prox);

        CHECK(isekai_rci_new("no_such_browser", NULL, NULL) == NULL, "engine 3 rejects unknown profile");
        isekai_free(rci_chrome);
    }

    /* 5e. leveled logging: default in range, clamps, and actually reaches
     * stderr (captured by swapping fd 2); level 0 must print nothing. */
    int dflt = isekai_log_level();
    CHECK(dflt >= ISEKAI_LOG_OFF && dflt <= ISEKAI_LOG_TRACE, "log level defaults inside 0..5");
    isekai_set_log_level(99);
    CHECK(isekai_log_level() == ISEKAI_LOG_TRACE, "log level clamps high to trace");
    isekai_set_log_level(-4);
    CHECK(isekai_log_level() == ISEKAI_LOG_OFF, "log level clamps low to off");

    /* one failing request per level, capturing whatever lands on stderr */
    long loud = 0, quiet = 0;
    char loudbuf[1024] = {0};
    for (int pass = 0; pass < 2; pass++) {
        isekai_set_log_level(pass == 0 ? ISEKAI_LOG_TRACE : ISEKAI_LOG_OFF);
        fflush(stderr);
        int saved = dup(2);
        FILE *cap = tmpfile();
        if (saved < 0 || !cap) { CHECK(0, "stderr capture for log test"); break; }
        dup2(fileno(cap), 2);
        IsekaiResponse lg; memset(&lg, 0, sizeof lg);
        /* dead port: offline, and it exercises both DEBUG (request) and ERROR */
        isekai_request(chrome, "GET", "http://127.0.0.1:1/", NULL, NULL, 0, &lg);
        fflush(stderr);
        dup2(saved, 2); close(saved);
        fseek(cap, 0, SEEK_END);
        long n = ftell(cap);
        rewind(cap);
        if (pass == 0) { loud = n; fread(loudbuf, 1, sizeof loudbuf - 1, cap); }
        else { quiet = n; }
        fclose(cap);
    }
    CHECK(loud > 0 && strstr(loudbuf, "DEBUG") && strstr(loudbuf, "ERROR"),
          "trace level writes DEBUG + ERROR lines to stderr");
    CHECK(quiet == 0, "level 0 writes nothing");
    isekai_set_log_level(ISEKAI_LOG_WARN);

    /* 5f. profile normalization: any spelling -> that engine's canonical name */
    char *c1 = isekai_profile_canonical("  Chrome 131 ", 1);
    CHECK(c1 && strcmp(c1, "chrome131") == 0, "canonical: 'Chrome 131' -> chrome131 (engine 1)");
    isekai_free_str(c1);
    char *c2 = isekai_profile_canonical("Safari-IOS-17.2", 1);
    CHECK(c2 && strcmp(c2, "safari_ios17_2") == 0, "canonical: 'Safari-IOS-17.2' -> safari_ios17_2");
    isekai_free_str(c2);
    char *c3 = isekai_profile_canonical("chrom999", 1);
    char *c3e = c3 ? NULL : isekai_last_error();
    CHECK(!c3 && c3e && strstr(c3e, "chrome"), "canonical: unknown name lists close matches");
    isekai_free_str(c3); isekai_free_str(c3e);
    /* engine 3 ships its own name set: a name it lacks must be refused, not guessed */
    char *c4 = isekai_profile_canonical("safari-ios-17.2", 3);
    char *c4e = c4 ? NULL : isekai_last_error();
    CHECK(!c4 && c4e && strstr(c4e, "engine 3") && strstr(c4e, "safari"),
          "canonical: engine 3 refuses a name only engine 1 has");
    isekai_free_str(c4); isekai_free_str(c4e);
    char *c5 = isekai_profile_canonical("chrome_131", 2);
    char *c5e = c5 ? NULL : isekai_last_error();
    CHECK(!c5 && c5e && strstr(c5e, "no profiles"), "canonical: engine 2 reports it has no profiles");
    isekai_free_str(c5); isekai_free_str(c5e);

    /* 5g. host log sink: same lines/levels, no stderr prefix, detach restores stderr */
    isekai_set_log_level(ISEKAI_LOG_TRACE);
    isekai_set_log_sink(log_sink, NULL);
    sink_lines = 0; sink_min = 99; sink_max = -1; sink_last[0] = 0;
    IsekaiResponse sl; memset(&sl, 0, sizeof sl);
    isekai_request(chrome, "GET", "http://127.0.0.1:1/", NULL, NULL, 0, &sl);
    CHECK(sink_lines >= 2 && sink_min == ISEKAI_LOG_ERROR && sink_max == ISEKAI_LOG_DEBUG,
          "log sink receives DEBUG+ERROR with their levels");
    CHECK(sink_last[0] && sink_last[0] != '[' && !strstr(sink_last, "] isekai "),
          "log sink line has no stderr prefix (host logger formats it)");
    isekai_free_bytes((unsigned char *)sl.body, sl.body_len + 1);
    isekai_free_str(sl.headers); isekai_free_str(sl.set_cookie); isekai_free_str(sl.url);
    isekai_set_log_sink(NULL, NULL);
    sink_lines = 0;
    isekai_set_log_level(ISEKAI_LOG_WARN);
    IsekaiResponse sl2; memset(&sl2, 0, sizeof sl2);
    isekai_request(chrome, "GET", "http://127.0.0.1:1/", NULL, NULL, 0, &sl2);
    isekai_free_bytes((unsigned char *)sl2.body, sl2.body_len + 1);
    isekai_free_str(sl2.headers); isekai_free_str(sl2.set_cookie); isekai_free_str(sl2.url);
    CHECK(sink_lines == 0, "detaching the sink stops delivery");

    /* 5h. ONE entry point for all three engines: engine comes from config, and
     * every handle answers isekai_request the same way. */
    IsekaiClient *u1 = isekai_client_new("Wreq", "Chrome 131", NULL, NULL);
    char *u1n = u1 ? isekai_engine(u1) : NULL;
    CHECK(u1 && u1n && strcmp(u1n, "wreq") == 0,
          "client_new(wreq, 'Chrome 131') works and reports engine wreq");
    isekai_free_str(u1n);

    IsekaiClient *u2 = isekai_client_new("CURL", NULL, NULL, chrome); /* chrome's jar */
    char *u2n = u2 ? isekai_engine(u2) : NULL;
    CHECK(u2 && u2n && strcmp(u2n, "curl") == 0, "client_new(curl) needs no profile");
    isekai_free_str(u2n);
    if (u2) {
        char *uh = isekai_cookie_header(u2, "https://www.example.com/");
        CHECK(uh && strstr(uh, "session=abc123"), "curl handle reads the shared jar");
        isekai_free_str(uh);

        IsekaiResponse ur; memset(&ur, 0, sizeof ur);
        if (isekai_request(u2, "GET", "https://httpbin.org/user-agent", NULL, NULL, 0, &ur) == 0) {
            CHECK(ur.status == 200 && ur.body && strstr(ur.body, "curl/"),
                  "isekai_request on a curl handle: 200 + non-browser UA");
        } else { printf("skip- unified curl GET (offline?)\n"); }
        isekai_free_bytes((unsigned char *)ur.body, ur.body_len + 1);
        isekai_free_str(ur.headers); isekai_free_str(ur.set_cookie); isekai_free_str(ur.url);

        /* engine 2 now writes Set-Cookie into the shared jar too */
        IsekaiResponse us; memset(&us, 0, sizeof us);
        if (isekai_request(u2, "GET", "https://httpbin.org/cookies/set?uk=eng2", NULL, NULL, 0, &us) == 0) {
            char *jh = isekai_cookie_header(chrome, "https://httpbin.org/x");
            CHECK(jh && strstr(jh, "uk=eng2"), "curl Set-Cookie reaches the shared jar");
            isekai_free_str(jh);
        } else { printf("skip- unified curl cookie write-back (offline?)\n"); }
        isekai_free_bytes((unsigned char *)us.body, us.body_len + 1);
        isekai_free_str(us.headers); isekai_free_str(us.set_cookie); isekai_free_str(us.url);
    }

    IsekaiClient *u3 = isekai_client_new("rci", "chrome150", NULL, chrome);
    char *u3n = u3 ? isekai_engine(u3) : NULL;
    CHECK(u3 && u3n && strcmp(u3n, "rci") == 0, "client_new(rci, chrome150) dispatches to engine 3");
    isekai_free_str(u3n);

    /* dropping impersonation silently is the bug this prevents */
    char *u2e = NULL;
    if (!isekai_client_new("curl", "chrome_131", NULL, NULL)) u2e = isekai_last_error();
    CHECK(u2e && strstr(u2e, "no TLS profile"), "client_new(curl, profile) refused with a reason");
    isekai_free_str(u2e);
    char *u4e = NULL;
    if (!isekai_client_new("netscape", NULL, NULL, NULL)) u4e = isekai_last_error();
    CHECK(u4e && strstr(u4e, "unknown engine") && strstr(u4e, "rci"),
          "client_new: unknown engine lists the valid ones");
    isekai_free_str(u4e);

    /* 6. error paths */
    CHECK(isekai_new("netscape_4") == NULL, "unknown profile rejected");
    char *e = isekai_last_error();
    CHECK(e && strstr(e, "unknown emulation profile"), "isekai_last_error names the bad profile");
    IsekaiResponse bad; memset(&bad, 0, sizeof bad);
    CHECK(isekai_request(chrome, "GET", "http://127.0.0.1:1/", NULL, NULL, 0, &bad) == -1,
          "transport error -> -1");
    IsekaiResponse badcurl; memset(&badcurl, 0, sizeof badcurl);
    CHECK(isekai_curl("GET", "http://127.0.0.1:1/", NULL, NULL, 0, &badcurl) == -1,
          "isekai_curl transport error -> -1");
    char *ce = isekai_last_error();
    CHECK(ce && strstr(ce, "curl:"), "isekai_curl error names libcurl");
    isekai_free_str(ce);
    isekai_free_str(e);

    /* cleanup */
    isekai_free_str(profiles); isekai_free_str(hdr); isekai_free_str(nomatch); isekai_free_str(dump);
    isekai_free_bytes((unsigned char *)bad.body, bad.body_len + 1);
    isekai_free_str(bad.headers); isekai_free_str(bad.set_cookie); isekai_free_str(bad.url);
    isekai_free_bytes((unsigned char *)badcurl.body, badcurl.body_len + 1);
    isekai_free_str(badcurl.headers); isekai_free_str(badcurl.set_cookie); isekai_free_str(badcurl.url);
    isekai_free(chrome); /* retained once in 5c -> one decrement left for final release */
    isekai_free(chrome);
    isekai_free(ff); isekai_free(ff2);
    isekai_free(u1); isekai_free(u2); isekai_free(u3);

    printf(fails ? "\n%d FAILURES\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
