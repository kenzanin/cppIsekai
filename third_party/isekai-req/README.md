# isekai-req

Three HTTP engines behind one C ABI and one cookie jar, as a loadable C library.
Replaces curl-impersonate where you need several browser TLS profiles AND a plain
curl fallback in ONE process without symbol clashes.

| # | Engine | Fingerprint | How |
|---|--------|-------------|-----|
| 1 | `wreq` | ~130 emulation profiles | linked in |
| 2 | system `libcurl` | none | linked in |
| 3 | [rust-curl-impersonate](https://github.com/crawler-requests/rust-curl-impersonate) | curl-impersonate presets + captured records | dlopen'd `.so` |

## Files
- `libisekai_req.so`  - engines 1+2 + the shared jar (BoringSSL + tokio inside; links system libcurl)
- `isekai_req.h`      - C/C++ header for all three engines
- `librust_curl_impersonate_ffi.so` - engine 3 (drop-in optional; absent = engine 3 disabled)
- `rci.h`             - engine 3's own header (its options JSON, its ABI)
- `test_ffi` / `test.c` - self-check (61 checks, no framework)
- `example.cpp` / `example` - C++ consumer sample
- `TODO.md`           - punch list (fixed bugs + open gaps)

## Link
```sh
cc -o app app.c -L. -lisekai_req -Wl,-rpath,$ORIGIN -pthread
```

## API (see isekai_req.h)
```c
/* Profiles: any spelling in, that engine's canonical name out */
char *canon = isekai_profile_canonical("Chrome 131", 1);        // "chrome131"
char *c3    = isekai_profile_canonical("chrome150", 3);         // engine 3's list
char *miss  = isekai_profile_canonical("safari-ios-17.2", 3);   // NULL + close matches
isekai_free_str(canon); isekai_free_str(c3); isekai_free_str(miss);

/* Clients: the same spellings are accepted here too */
IsekaiClient *chrome = isekai_new("Chrome 131");
IsekaiClient *ff     = isekai_new("firefox-147");  // same process, no crash

/* Or ONE entry point for all three engines (engine can come from config): */
IsekaiClient *c = isekai_client_new("wreq", "chrome_131", NULL, NULL);
// "curl" (no profile: real curl fingerprint) | "rci" (their own names)
char *which = isekai_engine(c);                     // "wreq" / "curl" / "rci"

/* Leveled log -> host logger (spdlog); NULL fn goes back to stderr */
void on_log(int level, const char *line, void *user);   // level = ISEKAI_LOG_*
isekai_set_log_level(ISEKAI_LOG_DEBUG);
isekai_set_log_sink(on_log, NULL);

IsekaiResponse r;
isekai_request(chrome, "GET", "https://example.com", NULL, NULL, 0, &r);
// r.status, r.body, r.body_len (binary-safe), r.headers, r.set_cookie, r.url

/* Engine 2: native libcurl fallback, same signature, no impersonation */
isekai_curl("GET", "https://example.com", NULL, NULL, 0, &r);

/* Per-request proxy + total timeout (NULL opts = client defaults) */
IsekaiOpts o = {"http://user:pass@127.0.0.1:8080", 5000, 2000};
isekai_request_opts(chrome, "GET", "https://example.com", NULL, NULL, 0, &o, &r);
isekai_curl_opts("GET", "https://example.com", NULL, NULL, 0, &o, &r);

/* Engine 3: rust-curl-impersonate, sharing chrome's jar. Same isekai_request(). */
IsekaiClient *rci = isekai_rci_new("chrome150", NULL, chrome);   /* profile + options JSON + jar source */
isekai_request(rci, "GET", "https://example.com", NULL, NULL, 0, &r);
char *state = isekai_rci_status();      // {"loaded":true,"path":"..."} or {"loaded":false,"error":"..."}
char *names = isekai_rci_profiles();    // its own name space, NOT isekai_profiles()

/* Two clients can share one jar (chrome -> firefox fallback) */
IsekaiClient *ff_shared = isekai_new_with_jar("firefox_147", chrome);

char *dump = isekai_cookies_dump_pairs(chrome);    // [{"url":..., "set_cookie":...}]
isekai_cookie_add(ff, line, url);                   // restore with its origin URL

/* MessagePack: JSON text <-> msgpack bytes (rmpv) */
size_t mlen;
unsigned char *mp = isekai_msgpack_from_json("{\"a\":1}", &mlen);
char *txt = isekai_msgpack_to_json(mp, mlen);      // -> {"a":1}
isekai_free_bytes(mp, mlen); isekai_free_str(txt);

/* Logging: ISEKAI_LOG=off|error|warn|info|debug|trace (default warn), or at runtime */
isekai_set_log_level(ISEKAI_LOG_DEBUG);   /* 0..5, out-of-range is clamped */
int lvl = isekai_log_level();

isekai_free_bytes((unsigned char *)r.body, r.body_len + 1); /* body is raw bytes */
isekai_free_str(s); /* every other returned char* */
isekai_free(chrome); isekai_free(ff); isekai_free(rci);
```

## Notes
- **Feature parity: everything except proxy/timeout on engine 3.** Headers, POST
  body (binary-safe), response headers JSON, `set_cookie`, final URL, shared jar,
  retain/free and the MessagePack bridge are identical across all three engines.
  MessagePack is a pure JSON<->bytes codec, so it is engine-independent by design.
  The one difference: engine 3 takes `proxy`/`timeout` at client construction
  (`isekai_rci_new` options JSON), so per-request `IsekaiOpts` is rejected with an
  error naming that limit.
- One constructor, one request call: `isekai_client_new("wreq"|"curl"|"rci", ...)`
  + `isekai_request(anyHandle, ...)`. A profile or options JSON passed to `curl` is
  refused rather than silently dropping impersonation; `isekai_engine(h)` tells you
  what a handle actually runs. `isekai_new` / `isekai_rci_new` / `isekai_curl` are
  still there for engine-specific needs.
- Profile names: `isekai_profiles()` returns engine 1's canonical list (e.g.
  `chrome131`, `firefox147`, `safari_ios17_2`); `isekai_rci_profiles()` returns
  engine 3's own list. `isekai_profile_canonical(name, engine)` accepts any
  spelling (`"Chrome 131"`, `"chrome-131"`, `"chrome_131"`, `"CHROME131"`) and
  returns that engine's canonical name, or NULL with the close matches it does
  have. `isekai_new` / `isekai_rci_new` tolerate the same spellings. The version
  sets differ per engine; the library never substitutes a nearest version behind
  your back, because that would silently change the fingerprint.
- Logging: `ISEKAI_LOG=off|error|warn|info|debug|trace` or
  `isekai_set_log_level()` (default warn). One line per event, serialised under a
  mutex. `isekai_set_log_sink(fn, user)` forwards every line to a host logger
  (spdlog in `example.cpp`): the level is `ISEKAI_LOG_*` and the line is the bare
  message, since the host formats timestamp/tag. Sinks run under the emit lock —
  keep them fast and do not call back into isekai_* logging.
- One `IsekaiClient` = one engine + one TLS fingerprint + one cookie jar; ONE
  shared tokio runtime for engines 1/2. Blocking API by design; call from worker
  threads. `isekai_retain(h)` before passing a handle to another thread,
  `isekai_free` to release.
- `IsekaiOpts.proxy` accepts `http://`/`https://`/`socks5://` (wreq) and any
  libcurl proxy string. `timeout_ms` (total) applies to engines 1/2;
  `connect_timeout_ms` applies to curl only (wreq has client-level connect timeout).
- Rebuild: `cargo build --release && cp target/release/libisekai_req.so .`
- `example.cpp` needs spdlog headers + `-lfmt` for the sink demo (guarded by
  `__has_include`, falls back to stderr); the library itself needs neither.
- Link: `-lisekai_req -ldl -lpthread -lm -lcurl` (system libcurl 8.x).
- Msgpack: Ext/Binary decode as null; non-string map keys stringified;
  NaN/Inf decode as null. Byte 0xc1 decodes as Nil (rmpv quirk), not an error.
- Native curl path: no browser fingerprint, but through a `curl` handle it is no
  longer stateless: the Cookie header comes from the shared jar and Set-Cookie goes
  back in (standalone `isekai_curl` still hands Set-Cookie back to the caller).
  libcurl drops its default User-Agent the moment CURLOPT_HTTPHEADER is set, so it
  is set explicitly as `curl/<version>`; a caller-supplied User-Agent still wins.

## Logging
Leveled, on stderr, one line per event:
```
[      0ms] isekai INFO  new wreq client profile=chrome_131 shared_jar=false
[    857ms] isekai INFO  wreq GET https://httpbin.org/user-agent -> 200 140B 851ms
[   2693ms] isekai INFO  rci: dlopen .../librust_curl_impersonate_ffi.so ok (RTLD_LOCAL)
```
- Level: `ISEKAI_LOG=off|error|warn|info|debug|trace` (default `warn`), or
  `isekai_set_log_level(n)` at runtime. Trade-off: `off` is fully silent, `error`
  logs every failure, `info` adds one line per request and per client created,
  `debug` adds the request line (method, url, header/body counts), redirect
  targets and cookie traffic, `trace` adds a body preview capped at 2 KiB.
- Every failure path funnels through one `set_err` choke point, so level >= ERROR
  cannot miss an error even if a call site forgot to log.
- Thread-safe: level is atomic, each line is written under a lock (no interleaving
  from concurrent requests), timestamps are ms since first use.

## Engine 3 (rust-curl-impersonate)
- Why a separate `.so`: both it and wreq link `btls-sys`, and Cargo allows one
  `links = "boringssl"` per dependency graph — the two are mutually exclusive as
  dependencies. It is `dlopen`'d with `RTLD_LOCAL` instead, so its BoringSSL stays
  out of the global namespace. Neither library exports OpenSSL/BoringSSL symbols,
  so the two stacks coexist (verified with `nm -D`, and the test suite exercises
  both in one process).
- Shipped binary: upstream release `v0.3.0` (ABI 2), x86_64-linux-gnu. Override
  the path with `ISEKAI_RCI_LIB=/abs/path/librust_curl_impersonate_ffi.so`.
  `isekai_rci_status()` reports what was loaded.
- Two dead ends, so nobody repeats them: `cargo add rust-curl-impersonate` fails
  on the `links = "boringssl"` conflict above, and building `main`/`v0.4.0` from
  source needs submodules (`git submodule update --init`) — `vendor/btls` is one.
  ABI 3 also lacks jar export (`discard_cookies` is ABI 4), hence v0.3.0.
- Cookies: the Cookie header comes from THIS handle's jar, and Set-Cookie from
  the response is added back through our RFC 6265 jar. CAVEAT (upstream): engine
  3's own internal jar is host-blind — it resends every cookie it has seen to
  every host. Use one engine-3 handle per site; do not point one handle at
  unrelated hosts.
- Per-request `IsekaiOpts` is rejected on this engine (`proxy`/`timeout` are
  client-level there): pass them in the `options_json` given to `isekai_rci_new`.
  Their ABI 2 accepts `timeout_ms`, `proxy`, `follow_redirects`, `follow_safe`,
  `pool_max_idle_per_host`, `headers`, `split_cookies`, `http1_only`; unknown keys
  are their error, surfaced through `isekai_last_error()`.
- A request body with interior NULs cannot carry per-request headers on this
  engine (their `rci_request` takes bytes but no headers).
- Their `rci_last_error()` returns a `const char *` owned by their thread-local:
  never free it (this library copies it and does not free it — that was a
  double free at thread exit).
- Building engine 3 from source: `git clone --recursive`, `cargo build -p
  rust-curl-impersonate-ffi --release`. The current `main` does not compile
  (calls `policy::*` helpers that are not in `policy.rs`); tag `v0.4.0` is the
  last consistent source, and it does not include the `discard_cookies` option
  (that is unreleased ABI 4, which would remove the host-blind-jar caveat).
