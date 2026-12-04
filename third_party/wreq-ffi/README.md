# wreq-ffi

Browser-impersonated HTTP (wreq) as a loadable C library. Replaces
curl-impersonate where you need multiple browser TLS profiles (chrome + firefox)
in ONE process without symbol clashes.

## Files
- `libwreq_ffi.so`  - the library (BoringSSL + tokio inside; links system libcurl)
- `wreq.h`          - C/C++ header
- `test_ffi` / `test.c` - self-check (31 checks; two browsers in one process, wreq + curl, cookies, msgpack, proxy/timeout, refcount)
- `example.cpp` / `example` - C++ consumer sample
- `TODO.md`         - punch list (fixed bugs + open gaps)

## Link
```sh
cc -o app app.c -L. -lwreq_ffi -Wl,-rpath,$ORIGIN
```

## API (see wreq.h)
```c
WiClient *chrome = wi_new("chrome_131");
WiClient *ff     = wi_new("firefox_147");   // same process, no crash

WiResponse r;
wi_request(chrome, "GET", "https://example.com", NULL, NULL, 0, &r);
// r.status, r.body, r.body_len (binary-safe), r.headers, r.set_cookie, r.url

/* Native libcurl fallback: same signature, no impersonation */
wi_curl("GET", "https://example.com", NULL, NULL, 0, &r);

/* Per-request proxy + total timeout (NULL opts = client defaults) */
WiOpts o = {"http://user:pass@127.0.0.1:8080", 5000, 2000};
wi_request_opts(chrome, "GET", "https://example.com", NULL, NULL, 0, &o, &r);
wi_curl_opts("GET", "https://example.com", NULL, NULL, 0, &o, &r);

/* Two clients can share one jar (chrome -> firefox fallback) */
WiClient *ff_shared = wi_new_with_jar("firefox_147", chrome);

char *dump = wi_cookies_dump_pairs(chrome);    // [{"url":..., "set_cookie":...}]
wi_cookie_add(ff, line, url);                   // restore with its origin URL

/* MessagePack: JSON text <-> msgpack bytes (rmpv) */
size_t mlen;
unsigned char *mp = wi_msgpack_from_json("{\"a\":1}", &mlen);
char *txt = wi_msgpack_to_json(mp, mlen);      // -> {"a":1}
wi_free_bytes(mp, mlen); wi_free_str(txt);

wi_free_bytes((unsigned char *)r.body, r.body_len + 1); /* body is raw bytes */
wi_free_str(s); /* every other returned char* */
wi_free(chrome); wi_free(ff);
```

## Notes
- Profile names: `wi_profiles()` returns the list (e.g. `chrome131`, `firefox147`,
  `safari_ios_17.2`, `opera131`); `wi_new` accepts `chrome_131` or `chrome131`.
- One `WiClient` = one TLS fingerprint + one cookie jar; ONE shared tokio runtime
  for all clients. Blocking API by design; call from worker threads.
  `wi_retain(h)` before passing a handle to another thread, `wi_free` to release.
- `WiOpts.proxy` accepts `http://`/`https://`/`socks5://` (wreq) and any libcurl
  proxy string. `timeout_ms` (total) applies to both engines;
  `connect_timeout_ms` applies to curl only (wreq has client-level connect timeout).
- Rebuild: `cargo build --release && cp target/release/libwreq_ffi.so .`
- Link: `-lwreq_ffi -ldl -lpthread -lm -lcurl` (system libcurl 8.x).
- Msgpack: Ext/Binary decode as null; non-string map keys stringified;
  NaN/Inf decode as null. Byte 0xc1 decodes as Nil (rmpv quirk), not an error.
- Native curl path: no browser fingerprint, headers JSON now populated;
  Set-Cookie returned for the caller to persist; use `wi_request` for impersonation.
