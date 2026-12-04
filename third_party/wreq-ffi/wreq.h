/* wreq_ffi - browser-impersonated HTTP (wreq) exposed over C ABI.
 * Link: -lwreq_ffi -ldl -lpthread -lm
 * Runtime: ship libwreq_ffi.so; all heavy deps (BoringSSL, tokio) are inside it.
 */
#ifndef WREQ_FFI_H
#define WREQ_FFI_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque client: one emulation profile + its own runtime + its own cookie jar.
 * Multiple instances with different browsers are safe in one process. */
typedef struct WiClient WiClient;

/* Per-request overrides. NULL = client defaults (30s total, no proxy).
 * proxy: "http://user:pass@host:port" or "socks5://host:port".
 * timeout_ms: total; connect_timeout_ms: connect phase (wreq: client-level only,
 * use 0 to keep the client's setting). */
typedef struct WiOpts {
    const char *proxy;
    long long timeout_ms;
    long long connect_timeout_ms;
} WiOpts;

/* Result of wi_request() / wi_curl(). Free char* fields with wi_free_str,
 * except body (wi_free_bytes(body, body_len + 1)). */
typedef struct WiResponse {
    long long status;       /* HTTP status code, 0 on transport failure */
    char *body;             /* decompressed body, NUL-terminated; NULL on error */
    size_t body_len;        /* real byte length; may contain interior NULs */
    char *headers;          /* JSON object {"Name": "value"} */
    char *set_cookie;       /* JSON array of raw Set-Cookie lines */
    char *url;              /* final URL after redirects */
} WiResponse;

/* Create a client. profile_name: e.g. "chrome_131", "firefox_147",
 * "safari_184", "opera_131", "" (no emulation). NULL/"" = plain client.
 * Returns NULL on failure; call wi_last_error(). */
WiClient *wi_new(const char *profile_name);

void wi_free(WiClient *h);

/* One request. method: "GET"/"POST"/...; headers_json: {"H":"v"} or NULL;
 * body/body_len: raw bytes (NULL = no body). Returns 0 and fills *out on
 * success (even for 4xx/5xx), -1 on transport/argument error (see
 * wi_last_error). */
int wi_request(WiClient *h,
               const char *method,
               const char *url,
               const char *headers_json,
               const char *body,
               size_t body_len,
               WiResponse *out);

/* Same as wi_request with proxy/timeout overrides (opts may be NULL). */
int wi_request_opts(WiClient *h, const char *method, const char *url,
                    const char *headers_json, const char *body, size_t body_len,
                    const WiOpts *opts, WiResponse *out);

/* Native system-libcurl transport (no browser impersonation) as a fallback for
 * hosts that reject wreq. Same signature as wi_request. Set-Cookie lines arrive
 * in out->set_cookie (feed into wi_cookie_add on a wreq handle to share a jar).
 * out->headers is "{}" on this path. */
int wi_curl(const char *method,
            const char *url,
            const char *headers_json,
            const char *body,
            size_t body_len,
            WiResponse *out);

/* Same as wi_curl with proxy/timeout overrides (opts may be NULL). */
int wi_curl_opts(const char *method, const char *url,
                 const char *headers_json, const char *body, size_t body_len,
                 const WiOpts *opts, WiResponse *out);

/* All cookies as JSON array of {"url":"...","set_cookie":"..."} pairs.
 * url is the origin the cookie came from; feed both fields back via
 * wi_cookie_add to restore host-only cookies correctly. Free with wi_free_str. */
char *wi_cookies_dump_pairs(WiClient *h);

/* All cookies in the jar as a JSON array of Set-Cookie lines (persist-ready).
 * NULL on null handle. Free with wi_free_str. */
char *wi_cookies_dump(WiClient *h);

/* New client sharing `source`'s cookie jar (source NULL = fresh jar).
 * Use for chrome -> firefox fallback without losing cf_clearance. */
WiClient *wi_new_with_jar(const char *profile_name, WiClient *source);

/* Add one ref to a handle before handing it to another thread.
 * Every wi_retain must be paired with a wi_free. */
void wi_retain(WiClient *h);

/* Feed one raw Set-Cookie line into the jar for `url`.
 * Returns 0 on success, -1 on parse failure (see wi_last_error). */
int wi_cookie_add(WiClient *h, const char *set_cookie_line, const char *url);

/* Cookie header value that would be sent to `url`: "a=1; b=2".
 * NULL if no cookies match. Free with wi_free_str. */
char *wi_cookie_header(WiClient *h, const char *url);

/* Valid profile names as a JSON array of strings. Free with wi_free_str. */
char *wi_profiles(void);

/* ---- MessagePack (rmpv) ----
 * JSON <-> MessagePack. Ext and Binary values decode as null (lossy);
 * non-string map keys are stringified on decode. Numbers keep integer
 * precision (up to u64/i64); NaN/Inf decode as null. */

/* Encode JSON text into freshly allocated MessagePack bytes.
 * On success returns a buffer and sets *out_len; free with
 * wi_free_bytes(buf, *out_len). On error returns NULL (see wi_last_error). */
unsigned char *wi_msgpack_from_json(const char *json_text, size_t *out_len);

/* Decode MessagePack bytes into a JSON text string. Free with wi_free_str.
 * NULL on parse error (see wi_last_error). */
char *wi_msgpack_to_json(const unsigned char *data, size_t len);

/* Free a buffer returned by wi_msgpack_from_json (len = *out_len) OR a
 * WiResponse.body (len = body_len + 1, for its trailing NUL). */
void wi_free_bytes(unsigned char *p, size_t len);

/* Last error message for this thread's last failing call. Free with wi_free_str. */
char *wi_last_error(void);

void wi_free_str(char *s);

#ifdef __cplusplus
}
#endif
#endif /* WREQ_FFI_H */
