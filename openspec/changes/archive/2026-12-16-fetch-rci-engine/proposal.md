## Why

`fa15a53` dropped the rci (curl-impersonate) engine from the host, but the vendored `libisekai_req.so` still carries engine 3 and the binary `librust_curl_impersonate_ffi.so` is restored into `third_party/isekai-req/`. rci impersonates beyond wreq's chrome149 ceiling (chrome150 and curl-impersonate presets) and passed a Cloudflare check that wreq could not, in one 12 MB in-process library instead of a full headless renderer.

## What Changes

- `[fetch] engine` accepts `rci` again (wreq | curl | rci); an unknown name still warns once and runs wreq.
- Profile resolution becomes engine-aware: engine number 1 for wreq, 3 for rci, none for curl; the Chrome ceiling and default profile come from the chosen engine's own profile list (`isekai_profiles` for wreq, `isekai_rci_profiles` for rci).
- rci takes proxy/timeout at client construction, so `client_for` keys its client cache on proxy for rci and passes `{"timeout_ms":..,"proxy":..}` as options JSON; per-request opts stay NULL on rci.
- The cookie jar stays host-owned: no rci internal jar export/import, one handle per (engine, profile, jar) so a handle never straddles sites.

## Impact

- `src/fetch/fetch_engine.cpp` (engine number, ceiling, client options, resolve_profile, engine_fetch), `src/fetch/fetch_engine.hpp` + `src/fetch/fetch.hpp` doc comments, `src/config/registry.hpp` engine doc, `tests/test_fetch.cpp`.
- No new CLI flag or ini key; `[fetch] engine = rci` is the same knob with its third value back.