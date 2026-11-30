## Decisions

### D1: tls-client as a dlopen'd Go c-shared library, JSON text ABI
One `libtlsc.so` covers every browser family, so chrome+firefox+system all work in one process — this removes the constraint that forced one linked engine per binary (see `fetch-engine-interchangeable`, D1) without an out-of-process helper (its D4 ceiling).
The ABI is `char* tlsc_fetch(char* json_spec)` returning `char*` plus `tlsc_free`; the same JSON-text contract the plugin runtime already uses. Symbols are resolved once with `dlsym` into a small fn-table, mirroring the existing `CurlApi` seam.
Rejected: linking the cgo archive statically — it pulls the Go runtime and C symbol conflicts into the binary for no benefit; dlopen keeps the daemon build free of cgo.

### D2: profile strings stay curl-flavoured at the boundary
Plugins and config already carry `chrome116`, `ff117`, `ff91esr`. Those names stay; a static table maps them to tls-client keys (`chrome116 -> chrome_120`, `ff117 -> firefox_117`). The mapping is a pure function, unit-testable without the library. Unknown or foreign-family profiles degrade to the engine default, matching `effective_profile()` behaviour.

### D3: config-supplied library path, not a build dependency
`fetch_tlsclient_lib` (config registry, `CPPISEKAI_FETCH_TLSCLIENT_LIB`) points at the `.so`. Missing file is a clean error at first fetch, never a silent fallback to a different engine — a silent fingerprint change is worse than a failed request. Building the library is a documented `go build -buildmode=c-shared` step, not part of `xmake -y`, so the zero-warning C++ build stays Go-free.

### D4: one request per subprocess-free call, no cookie persistence
Each fetch is stateless: a fresh cookie jar and client per spec, matching current behaviour. Keeping connections alive between requests is out of scope; the spike showed per-request cost is dominated by TLS handshake, which the renderer path already pays.

### D5: ponytail ceiling
The renderer branch (lightpanda/obscura) and the plain `req.plain` path are untouched: TLS fingerprinting does not solve JS challenges, and plain requests still need no impersonation. Streaming bodies and HTTP/3 are unsupported by the JSON ABI; add a streaming fn earlier only if a plugin needs one.
