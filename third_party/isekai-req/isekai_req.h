/* isekai_req - three HTTP engines behind one C ABI with one cookie jar:
 *   1. wreq                  browser emulation, ~130 profiles (linked in)
 *   2. system libcurl        plain curl, no fingerprint (linked in)
 *   3. rust-curl-impersonate curl-impersonate on BoringSSL (dlopen'd .so)
 * Link: -lisekai_req -ldl -lpthread -lm -lcurl
 * Runtime: ship libisekai_req.so; BoringSSL, tokio and libcurl's glue are inside.
 * Engine 3 needs librust_curl_impersonate_ffi.so next to it (or ISEKAI_RCI_LIB).
 */
#ifndef ISEKAI_REQ_H
#define ISEKAI_REQ_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque client: one engine + one emulation profile + its own cookie jar.
 * Multiple instances with different browsers (or engines) are safe in one process. */
typedef struct IsekaiClient IsekaiClient;

/* Per-request overrides. NULL = client defaults (30s total, no proxy).
 * proxy: "http://user:pass@host:port" or "socks5://host:port".
 * timeout_ms: total; connect_timeout_ms: connect phase (wreq: client-level only,
 * use 0 to keep the client's setting). */
typedef struct IsekaiOpts {
    const char *proxy;
    long long timeout_ms;
    long long connect_timeout_ms;
} IsekaiOpts;

/* Result of isekai_request() / isekai_curl(). Free char* fields with isekai_free_str,
 * except body (isekai_free_bytes(body, body_len + 1)). */
typedef struct IsekaiResponse {
    long long status;       /* HTTP status code, 0 on transport failure */
    char *body;             /* decompressed body, NUL-terminated; NULL on error */
    size_t body_len;        /* real byte length; may contain interior NULs */
    char *headers;          /* JSON object {"Name": "value"} */
    char *set_cookie;       /* JSON array of raw Set-Cookie lines */
    char *url;              /* final URL after redirects */
} IsekaiResponse;

/* Create a client. profile_name: e.g. "chrome_131", "firefox_147",
 * "safari_184", "opera_131", "" (no emulation). NULL/"" = plain client.
 * Returns NULL on failure; call isekai_last_error(). */
IsekaiClient *isekai_new(const char *profile_name);

void isekai_free(IsekaiClient *h);

/* One request. method: "GET"/"POST"/...; headers_json: {"H":"v"} or NULL;
 * body/body_len: raw bytes (NULL = no body). Returns 0 and fills *out on
 * success (even for 4xx/5xx), -1 on transport/argument error (see
 * isekai_last_error). */
int isekai_request(IsekaiClient *h,
               const char *method,
               const char *url,
               const char *headers_json,
               const char *body,
               size_t body_len,
               IsekaiResponse *out);

/* Same as isekai_request with proxy/timeout overrides (opts may be NULL). */
int isekai_request_opts(IsekaiClient *h, const char *method, const char *url,
                    const char *headers_json, const char *body, size_t body_len,
                    const IsekaiOpts *opts, IsekaiResponse *out);

/* Native system-libcurl transport (no browser impersonation) as a fallback for
 * hosts that reject wreq. Same signature as isekai_request. Set-Cookie lines arrive
 * in out->set_cookie (feed into isekai_cookie_add on a wreq handle to share a jar).
 * out->headers is "{}" on this path. */
int isekai_curl(const char *method,
            const char *url,
            const char *headers_json,
            const char *body,
            size_t body_len,
            IsekaiResponse *out);

/* Same as isekai_curl with proxy/timeout overrides (opts may be NULL). */
int isekai_curl_opts(const char *method, const char *url,
                 const char *headers_json, const char *body, size_t body_len,
                 const IsekaiOpts *opts, IsekaiResponse *out);

/* All cookies as JSON array of {"url":"...","set_cookie":"..."} pairs.
 * url is the origin the cookie came from; feed both fields back via
 * isekai_cookie_add to restore host-only cookies correctly. Free with isekai_free_str. */
char *isekai_cookies_dump_pairs(IsekaiClient *h);

/* All cookies in the jar as a JSON array of Set-Cookie lines (persist-ready).
 * NULL on null handle. Free with isekai_free_str. */
char *isekai_cookies_dump(IsekaiClient *h);

/* New client sharing `source`'s cookie jar (source NULL = fresh jar).
 * Use for chrome -> firefox fallback without losing cf_clearance. */
IsekaiClient *isekai_new_with_jar(const char *profile_name, IsekaiClient *source);

/* Add one ref to a handle before handing it to another thread.
 * Every isekai_retain must be paired with a isekai_free. */
void isekai_retain(IsekaiClient *h);

/* Feed one raw Set-Cookie line into the jar for `url`.
 * Returns 0 on success, -1 on parse failure (see isekai_last_error). */
int isekai_cookie_add(IsekaiClient *h, const char *set_cookie_line, const char *url);

/* Cookie header value that would be sent to `url`: "a=1; b=2".
 * NULL if no cookies match. Free with isekai_free_str. */
char *isekai_cookie_header(IsekaiClient *h, const char *url);

/* Valid profile names as a JSON array of strings (these are the canonical
 * spellings isekai_profile_canonical returns). Free with isekai_free_str. */
char *isekai_profiles(void);

/* Canonical spelling of a profile name for one engine, so C++ callers never
 * guess case/underscores/version formatting:
 *     "Chrome 131" / "chrome-131" / "CHROME131"  ->  "chrome_131"
 * engine: 1 (or 0) = wreq, 3 = rust-curl-impersonate. Engine 2 (native curl)
 * has no emulation profiles.
 * Returns an allocated canonical name (isekai_free_str), or NULL with
 * isekai_last_error() naming the close matches that engine does have
 * (e.g. engine 1 has chrome_131, engine 3 has chrome150). */
char *isekai_profile_canonical(const char *name, int engine);

/* ---- MessagePack (rmpv) ----
 * JSON <-> MessagePack. Ext and Binary values decode as null (lossy);
 * non-string map keys are stringified on decode. Numbers keep integer
 * precision (up to u64/i64); NaN/Inf decode as null. */

/* Encode JSON text into freshly allocated MessagePack bytes.
 * On success returns a buffer and sets *out_len; free with
 * isekai_free_bytes(buf, *out_len). On error returns NULL (see isekai_last_error). */
unsigned char *isekai_msgpack_from_json(const char *json_text, size_t *out_len);

/* Decode MessagePack bytes into a JSON text string. Free with isekai_free_str.
 * NULL on parse error (see isekai_last_error). */
char *isekai_msgpack_to_json(const unsigned char *data, size_t len);

/* Free a buffer returned by isekai_msgpack_from_json (len = *out_len) OR a
 * IsekaiResponse.body (len = body_len + 1, for its trailing NUL). */
void isekai_free_bytes(unsigned char *p, size_t len);

/* ---- Engine 3: rust-curl-impersonate ------------------------------------
 * A second curl-impersonate (BoringSSL) stack, opened at runtime with dlopen.
 * It cannot be linked in: Cargo allows one `links = "boringssl"` per graph, and
 * wreq (engine 1) already claims it. Ship librust_curl_impersonate_ffi.so next
 * to this one, or set ISEKAI_RCI_LIB=<path>. RTLD_LOCAL keeps its BoringSSL
 * symbols out of the global namespace; neither library exports OpenSSL/BoringSSL
 * entry points (verified with nm -D).
 *
 * profile: a name from isekai_rci_profiles() - curl-impersonate presets
 *   (chrome150, firefox147, safari260, okhttp4_android, ...) plus captured
 *   records. NOT the same namespace as isekai_profiles().
 * options_json: their client options or NULL: {"proxy":"socks5://h:1080",
 *   "timeout_ms":8000, "headers":[["k","v"]], "insecure":true, ...} (see rci.h
 *   for the exact set the loaded ABI version accepts; an unknown key is their
 *   error, reported via isekai_last_error).
 * jar_source: NULL for a fresh jar, or another client to share its jar.
 * Returns NULL with isekai_last_error() when the .so is missing or the profile
 * is unknown.
 *
 * COOKIES: the Cookie header comes from THIS handle's jar and Set-Cookie from
 * the response lands back in it, so persistence is shared with the other
 * engines. CAVEAT (upstream, ABI 2/3): rust-curl-impersonate's own internal jar
 * is host-blind - it resends every cookie it has seen to every host. Use one
 * engine-3 handle per site, and do not point one handle at unrelated hosts.
 *
 * Requests go through isekai_request / isekai_request_opts like any handle.
 * Their C ABI only takes proxy/timeout at construction, so passing a non-NULL
 * opts to isekai_request on engine 3 fails with an error saying so. A binary
 * body with interior NULs cannot carry per-request headers on this engine. */
IsekaiClient *isekai_rci_new(const char *profile, const char *options_json,
                             IsekaiClient *jar_source);

/* ---- One constructor for all three engines ------------------------------
 * engine: "wreq" | "curl" | "rci" (case/`_`/`-`/space ignored; "" = wreq).
 * profile / options_json / jar_source mean exactly what they mean in isekai_new
 * (wreq), isekai_rci_new (rci) and none (curl, which has no TLS profile and
 * takes proxy/timeout per request). Passing a profile or options_json to curl
 * is an error rather than a silent fallback, because dropping impersonation
 * quietly is how you get 403s nobody can explain.
 *
 *   IsekaiClient *c = isekai_client_new("wreq", "Chrome 131", NULL, NULL);
 *   isekai_request(c, "GET", url, NULL, NULL, 0, &r);   // same call for all 3
 *   char *which = isekai_engine(c);                     // "wreq"
 *
 * Handles from all three engines share the cookie jar rule: the Cookie header
 * comes from the handle's jar and Set-Cookie lands back in it (engine 1 keeps
 * the jar natively). */
#define ISEKAI_ENGINE_WREQ "wreq"
#define ISEKAI_ENGINE_CURL "curl"
#define ISEKAI_ENGINE_RCI  "rci"
IsekaiClient *isekai_client_new(const char *engine, const char *profile,
                                const char *options_json,
                                IsekaiClient *jar_source);

/* Engine name of a handle: "wreq", "curl" or "rci". Free with isekai_free_str. */
char *isekai_engine(IsekaiClient *h);

/* {"loaded":true,"path":"..."} or {"loaded":false,"error":"..."}.
 * Free with isekai_free_str. */
char *isekai_rci_status(void);

/* Profile names accepted by isekai_rci_new, JSON array. Free with isekai_free_str. */
char *isekai_rci_profiles(void);

/* Last error message for this thread's last failing call. Free with isekai_free_str. */
char *isekai_last_error(void);

void isekai_free_str(char *s);

/* ---- Leveled logging (stderr) -------------------------------------------
 * Default level comes from ISEKAI_LOG=off|error|warn|info|debug|trace, else
 * warn (problems only). Each event is one line:
 *   [   1234ms] isekai INFO  wreq GET https://host/ -> 200 5120B 87ms
 * Level 4 adds request line/headers and redirect targets; level 5 adds a
 * body preview capped at 2 KiB. Every failure is logged at level 1 from one
 * choke point, so nothing can fail silently. Thread-safe: the level is
 * atomic and lines are written under a lock (no interleaving). */
#define ISEKAI_LOG_OFF 0
#define ISEKAI_LOG_ERROR 1
#define ISEKAI_LOG_WARN 2
#define ISEKAI_LOG_INFO 3
#define ISEKAI_LOG_DEBUG 4
#define ISEKAI_LOG_TRACE 5

/* Set at runtime; values outside 0..5 are clamped. Cheap enough per call. */
void isekai_set_log_level(int level);

/* Current level (0..5), after the ISEKAI_LOG env default is resolved. */
int isekai_log_level(void);

/* ---- Log sink: route lines into the host logger (spdlog, etc.) ----------
 * fn(level, line, user) is called for every event at or below the current
 * level. level is one of ISEKAI_LOG_*; line is the message WITHOUT the
 * stderr prefix ("[ 12ms] isekai INFO  ") because the host logger supplies
 * its own timestamp/level tag. line is NUL-terminated and valid only during
 * the call. Called under the emit lock: do not call back into isekai_* from
 * the sink, and keep it fast. Pass fn = NULL to go back to stderr. */
typedef void (*isekai_log_sink_fn)(int level, const char *line, void *user);
void isekai_set_log_sink(isekai_log_sink_fn fn, void *user);

#ifdef __cplusplus
}
#endif
#endif /* ISEKAI_REQ_H */
