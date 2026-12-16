## Decisions

### D1: engine number is the only per-engine switch
`engine_number(id)` maps wreq->1, curl->2, rci->3 and feeds one place each for canonical spelling, ceiling learning and client options. No second table of engine names.

### D2: ceiling is learned per engine
`learn_profile_ceiling()` reads the profile list of the selected engine (`isekai_profiles` for wreq, `isekai_rci_profiles` for rci), so `chrome150` resolves on rci and clamps to `chrome149` on wreq without asking the resolver for a name the engine never had.

### D3: rci options ride the client key
rci rejects per-request opts, so proxy and timeout are passed at construction; the client cache key gains the proxy for engine 3 only. wreq and curl keep per-request opts and their key stays (engine, profile, jar). Timeout at construction is the fixed 30 s default because the cache key must not grow per request timeout; a `no_retry` or short-timeout caller still gets its own per-request timeout on wreq/curl.

### D4: cookies stay host-owned
The FFI jar is never read or written by the host: the Cookie header comes from the Netscape jar and Set-Cookie is merged back into it. One handle per (engine, profile, jar) keeps rci's host-blind internal jar from straddling sites.

### D5: binary lives in the repo
`librust_curl_impersonate_ffi.so` (11.7 MB) and `rci.h` are committed under `third_party/isekai-req/`, restored from `fa15a53^`. The library finds it next to `libisekai_req.so`; `ISEKAI_RCI_LIB` stays an override, not the default path.