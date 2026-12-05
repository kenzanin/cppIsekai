# isekai-req punch list

Gaps found while evaluating wreq / curl-impersonate for cppIsekai's `fetch` gate.
Status `[x]` = done in `tmp/isekai-req`, `[ ]` = open.

## Bugs (proven)

- [x] **Binary bodies corrupted.** Was `resp.text()` (U+FFFD replacement).
  Now `resp.bytes()` + `IsekaiResponse.body_len` on all engines; interior NULs
  preserved. Free with `isekai_free_bytes(body, body_len + 1)`.
- [x] **`isekai_profiles()` names rejected by `isekai_new()`.** Both sides normalized
  (separators dropped, lowercased); 133/133 round-trip.
- [x] **Native curl backend missing.** `isekai_curl()` added (system libcurl,
  same signature as `isekai_request`); coexists with wreq clients in one process.
  Custom headers, POST body, Set-Cookie capture, redirect/timeout, binary-safe body.
- [x] **JSON/MessagePack bridge.** `isekai_msgpack_from_json` / `isekai_msgpack_to_json`
  / `isekai_free_bytes` (rmpv). Ext/Binary decode as null, non-string keys
  stringified, NaN/Inf -> null; rmpv decodes byte 0xc1 as Nil, not error.
- [x] **No leveled logging (debugging was blind).** Six levels (`isekai_set_log_level`,
  `ISEKAI_LOG` env, default warn), one line per event with ms timestamps and a
  mutex so concurrent threads never interleave. Every failure funnels through
  `set_err`, so nothing fails silently; `debug` adds the request line + cookie
  traffic, `trace` a 2 KiB body preview. dlopen failures in engine 3 are logged
  per candidate path with the loader's reason.
- [x] **Profile names had to be guessed per engine.** `isekai_profile_canonical(name,
  engine)` maps any spelling ("Chrome 131", "chrome-131", "CHROME131") to that
  engine's canonical name; `isekai_new` / `isekai_rci_new` accept the same
  spellings. A miss returns NULL and `isekai_last_error()` lists the close
  matches that engine actually has, so nobody mixes engine 1's and engine 3's
  version sets by accident.
- [x] **Log lines only went to stderr.** `isekai_set_log_sink(fn, user)` forwards
  every line to a host logger (spdlog in `example.cpp`); the message carries no
  timestamp/level prefix since the host formats it, the level is `ISEKAI_LOG_*`,
  and `fn = NULL` goes back to stderr.
- [x] **Third engine: rust-curl-impersonate.** Cannot be a Cargo dependency (it and
  wreq both `links = "boringssl"`), so it is `dlopen`'d with RTLD_LOCAL from
  `librust_curl_impersonate_ffi.so`. `isekai_rci_new/_status/_profiles` added;
  requests go through the normal `isekai_request`, and its Set-Cookie lands in
  the shared jar.
- [x] **Double free at exit when engine 3 was used** (all checks green, then
  `__call_tls_dtors` aborted). Cause: we called `rci_string_free()` on the
  `const char *` from `rci_last_error()`, which their library owns in a
  thread-local `CString` — the TLS destructor then freed it again. Fixed: copy,
  never free. Found with an ASan build of `test.c` (prebuilt `.so` included); no
  ASan report afterwards.
- [x] **`dlopen` of a bare name failed** (ld.so does not search CWD). The loader
  now resolves next to this `.so` via `dladdr`, then CWD, then bare name;
  `ISEKAI_RCI_LIB` overrides.

## Closed (was open)

- [x] **`LAST_ERROR` is process-global, not thread-local.** Replaced the
  `static Mutex<String>` with `thread_local! { RefCell<String> }`; a failure on
  thread A no longer leaks into thread B's `isekai_last_error()`.
- [x] **One tokio multi-thread runtime per client.** `static OnceLock<Runtime>`
  shared by all `IsekaiClient`s; N clients no longer spawn N*threads.
- [x] **Cookie persistence loses the originating URL.** `isekai_cookies_dump_pairs()`
  returns `{"url", "set_cookie"}` pairs; the URL is recorded at `isekai_cookie_add`
  and on every response's Set-Cookie, so subdomain cookies restore exactly.
  `isekai_cookies_dump()` kept for old callers.
- [x] **Jar cannot be shared between clients.** `isekai_new_with_jar(profile, src)`
  builds a new profile on the same `Arc<Jar>` + origin map (chrome -> firefox
  fallback keeps `cf_clearance`); `isekai_rci_new(profile, opts, src)` does the
  same for engine 3.
- [x] **`isekai_free` is unsafe under concurrency.** Handles are `Arc<IsekaiClient>`;
  `isekai_retain()` before sharing across threads, each retain paired with
  `isekai_free`. Caveat: a caller that frees without retaining is still UB — a C
  ABI cannot enforce ownership.
- [x] **Per-request timeout / proxy.** `IsekaiOpts { proxy, timeout_ms,
  connect_timeout_ms }` + `isekai_request_opts` / `isekai_curl_opts`.
  `connect_timeout_ms` applies to curl; wreq only supports it at client build
  time (per-request `connect_timeout` does not exist in wreq 0.16.5). Engine 3
  takes both at construction only — a non-NULL opts on an engine-3 handle is an
  explicit error.
- [x] **curl response headers JSON.** `header_function` now fills a JSON map
  (last value wins); Set-Cookie still goes to `set_cookie` as well.

- [x] **Three constructors, one request call.** `isekai_client_new(engine, profile,
  options_json, jar_source)` takes `"wreq" | "curl" | "rci"` (any spelling; `""`
  = wreq), so the engine can come from config with one call site.
  `isekai_engine(h)` reports what a handle runs. Profile/options given to curl are
  an error, not a silent fallback. Old constructors kept (thin wrappers).
- [x] **curl backend had no jar and no User-Agent.** A `curl` handle now reads the
  shared jar's Cookie header and writes Set-Cookie back, same as engine 3. libcurl
  drops its default UA as soon as `CURLOPT_HTTPHEADER` is set, so it is set
  explicitly (`curl/<version>`, a caller-supplied UA still wins).

## Remaining ceilings (deliberate, not bugs)

- [ ] **wreq client-level connect timeout.** Needs `isekai_new_with_opts()` if a
  caller wants `connect_timeout` for wreq (per-request only affects `timeout`).
- [ ] **Proxy auth / custom headers.** IsekaiOpts has a URL (with inline
  `user:pass@`); a `Proxy::basic_auth`/`custom_http_headers` binding can be added
  when a caller needs header-based proxy auth.
- [ ] **Engine 3 internal jar is host-blind (upstream, ABI 2/3).** Their
  `ChangeLog::cookies()` ignores the URI, so their jar resends every cookie it has
  seen to every host. Contained by: our jar builds the Cookie header, and one
  handle per site. Removed upstream by `discard_cookies` (unreleased ABI 4); swap
  the `.so` when they publish it.
- [ ] **Engine 3 body with interior NULs + per-request headers.** Their
  `rci_request` takes bytes but no headers; `rci_request_with` takes headers but a
  NUL-terminated body. Currently an explicit error instead of a silent drop.
- [ ] **Engine 3 built from source.** `main` does not compile (calls
  `policy::*` helpers absent from `policy.rs`); tag `v0.4.0` needs
  `git submodule update --init` for `vendor/btls*`. Shipped binary is upstream's
  prebuilt `v0.3.0` x86_64-linux-gnu instead.

## Verification

`test.c` (61 checks, no framework) covers: two browser clients in one process,
three engines in one process (incl. the dlopen'd second BoringSSL), thread-local
error, profile listing, wreq GET, curl POST with custom header, cookie
dump/restore across clients (URL pairs + shared jar + engine-3 write-back),
refcount, per-request proxy/timeout on engines 1/2, engine-3 client-level proxy,
msgpack round-trip incl. u64 max + error paths, transport failures on all
engines, log level default/clamp and stderr capture proving trace emits
DEBUG+ERROR while level 0 emits nothing, profile canonicalization (any spelling,
unknown name -> suggestions, per-engine name sets, engine 2 has no profiles), and
the log sink (levels arrive, no stderr prefix, detach stops delivery), and the
unified entry point (all three engines through `isekai_client_new`, curl reading
and writing the shared jar, profile-on-curl and unknown-engine refusals).
`example.cpp` is the C++ consumer sample (spdlog sink, canonical profiles).
Build test with `-pthread` (the thread-local error check).

An ASan build of the same test (`cc -g -fsanitize=address ...`) reports nothing.
The prebuilt engine-3 `.so` is not instrumented, but ASan's malloc interceptors
still check its heap traffic.

Rebuild: `cargo build --release && cp target/release/libisekai_req.so .`
Test: `cc -O1 -Wall -o test_ffi test.c -L. -lisekai_req -Wl,-rpath,'$ORIGIN' -pthread && ./test_ffi`
