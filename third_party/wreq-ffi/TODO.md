# wreq-ffi punch list

Gaps found while evaluating wreq as a replacement for `tls-client` + `curl-impersonate`
in cppIsekai's `fetch` gate. Status `[x]` = done in `tmp/wreq-ffi`, `[ ]` = open.

## Bugs (proven)

- [x] **Binary bodies corrupted.** Was `resp.text()` (U+FFFD replacement).
  Now `resp.bytes()` + `WiResponse.body_len` on both transports; interior NULs
  preserved. Free with `wi_free_bytes(body, body_len + 1)`.
- [x] **`wi_profiles()` names rejected by `wi_new()`.** Both sides normalized
  (separators dropped, lowercased); 133/133 round-trip.
- [x] **Native curl backend missing.** `wi_curl()` added (system libcurl,
  same signature as `wi_request`); coexists with wreq clients in one process.
  Custom headers, POST body, Set-Cookie capture, redirect/timeout, binary-safe
  body. Response headers JSON stays `"{}"` on this path.
- [x] **JSON/MessagePack bridge.** `wi_msgpack_from_json` / `wi_msgpack_to_json`
  / `wi_free_bytes` (rmpv). Ext/Binary decode as null, non-string keys
  stringified, NaN/Inf -> null; rmpv decodes byte 0xc1 as Nil, not error.

## Open

- [x] **`LAST_ERROR` is process-global, not thread-local.** Replaced the
  `static Mutex<String>` with `thread_local! { RefCell<String> }`; a failure on
  thread A no longer leaks into thread B's `wi_last_error()`.
- [x] **One tokio multi-thread runtime per client.** `static OnceLock<Runtime>`
  shared by all `WiClient`s; N clients no longer spawn N*threads.
- [x] **Cookie persistence loses the originating URL.** `wi_cookies_dump_pairs()`
  returns `{"url", "set_cookie"}` pairs; the URL is recorded at `wi_cookie_add`
  and on every response's Set-Cookie, so subdomain cookies restore exactly.
  `wi_cookies_dump()` kept for old callers.
- [x] **Jar cannot be shared between clients.** `wi_new_with_jar(profile, src)`
  builds a new profile on the same `Arc<Jar>` + origin map (chrome -> firefox
  fallback keeps `cf_clearance`). curl still has no jar by design: its Set-Cookie
  comes back in `WiResponse.set_cookie` for the caller to feed into wreq.
- [x] **`wi_free` is unsafe under concurrency.** Handles are `Arc<WiClient>`;
  `wi_retain()` before sharing across threads, each retain paired with `wi_free`.
  Caveat: a caller that frees without retaining is still UB — C ABI cannot
  enforce ownership.
- [x] **Per-request timeout / proxy.** `WiOpts { proxy, timeout_ms,
  connect_timeout_ms }` + `wi_request_opts` / `wi_curl_opts`. `connect_timeout_ms`
  applies to curl; wreq only supports it at client build time (per-request
  `connect_timeout` does not exist in wreq 0.16.5).
- [x] **curl response headers JSON.** `header_function` now fills a JSON map
  (last value wins); Set-Cookie still goes to `set_cookie` as well.

## Remaining ceilings (deliberate, not bugs)

- [ ] **wreq client-level connect timeout.** Needs `wi_new_with_opts()` if a
  caller wants `connect_timeout` for wreq (per-request only affects `timeout`).
- [ ] **Proxy auth / custom headers.** WiOpts has a URL (with inline
  `user:pass@`); a `Proxy::basic_auth`/`custom_http_headers` binding can be
  added when a caller needs header-based proxy auth.

## Verification

`test.c` (31 checks, no framework) covers: two browser clients in one process,
thread-local error, profile listing, wreq GET, curl POST with custom header,
cookie dump/restore across clients (incl. URL pairs + shared jar), refcount,
per-request proxy/timeout on both engines, msgpack round-trip incl. u64 max
+ error paths, transport failures on both engines. `example.cpp` is the C++
consumer sample. Build test with `-pthread` (the thread-local error check).

Rebuild: `cargo build --release && cp target/release/libwreq_ffi.so .`
Test: `cc -O1 -Wall -o test_ffi test.c -L. -lwreq_ffi -Wl,-rpath,'$ORIGIN' && ./test_ffi`
