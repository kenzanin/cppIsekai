# Drop the rci engine (curl-impersonate) from the fetch gate

Engine 3 (`rci`, rust-curl-impersonate on its own BoringSSL) was carried into
`isekai-req` as a third transport. Nothing in the tree selects it: `[fetch] engine`
defaults to `wreq`, no plugin pins it, and every live probe that mattered passed on
wreq. Keeping it costs a 12 MB dlopened `.so`, a second profile name space, a
construction-time proxy/timeout path that makes clients unshareable across proxies,
and a documented cross-host cookie leak.

## What changes

- `[fetch] engine` accepts `wreq` (default) and `curl` only; any other value logs one
  warning and runs `wreq`.
- `src/fetch/fetch_engine.cpp` loses `engine_number()`'s rci branch, the
  `chrome150` default for engine 3, the construction-time client options and the
  proxy-in-client-key rule.
- `third_party/isekai-req/librust_curl_impersonate_ffi.so` and `rci.h` are deleted.
  The vendored Rust crate keeps its `mod rci` (engine 3 disables itself when the
  `.so` is absent), so `libisekai_req.so` is untouched and needs no rebuild.

## Out of scope

Rebuilding `libisekai_req.so` without engine 3 — the crate is a vendored copy and the
present binary already degrades to "engine 3 disabled" with the `.so` gone.