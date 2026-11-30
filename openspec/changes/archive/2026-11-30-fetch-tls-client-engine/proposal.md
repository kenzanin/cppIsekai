## Why

`fetch_engine` currently links exactly one curl-impersonate engine per binary (chrome or firefox, or system curl). chrome (BoringSSL) and firefox (NSS) cannot coexist in one process — they interpose each other's symbols and fault inside `curl_multi_perform` — so a user who needs both fingerprints needs two binaries.

A spike (`tmp/spike-tlsclient`) proved the alternative: `bogdanfinn/tls-client` built as a Go cgo `c-shared` library (`libtlsc.so`, ~18 MB) loaded with dlopen serves real requests through a JSON text ABI, and every profile yields a distinct JA3/JA4/Akamai-h2 fingerprint (5/5 distinct JA3 across chrome_120, chrome_124, firefox_120, firefox_148, safari_16_0). One library covers chrome, firefox, safari, iOS and android fingerprints in a single process, because all of it is pure Go with no SSL stack interposition.

Spike measurables (comix.to, 434 KB page): tls-client chrome_120 200 in 645 ms, firefox_148 200 in 487 ms; fork+exec curl average 894 ms, tls-client 5x sequential average 977 ms. RSS 18 MiB -> 48 MiB after load plus two fetches. The library does **not** defeat a Cloudflare JS challenge (4ucomics blocks both engines); that stays the headless renderer's job, unchanged.

## What Changes

- New fetch backend `tlsclient`: `src/fetch/fetch_tlsclient.cpp` dlopens a Go c-shared library at runtime (`RTLD_NOW|RTLD_LOCAL`) and calls `tlsc_fetch(json) -> json` / `tlsc_free(ptr)`. Same JSON-text data contract as the plugin ABI, so no new marshalling dependency.
- `fetch_engine` gains the value `tlsclient`. It links no curl-impersonate library; the `.so` path comes from config (`fetch_tlsclient_lib`), loaded once on first use.
- Profile strings keep their current public form (`chrome116`, `ff117`) and map to the nearest tls-client profile (`chrome_120`, `firefox_117`); an unmappable profile degrades to the engine default the same way `effective_profile()` already does.
- `fetch::sync()` routes to the tls-client backend when the configured engine is `tlsclient`, keeping the existing proxy rule, loopback exemption and renderer branch untouched.
- The library itself is a build artifact: a small Go shim (`fetch/tlsclient/` in-repo) is compiled with `go build -buildmode=c-shared`, or a prebuilt `.so` is pointed at by config.

## Capabilities

### Modified Capabilities
- `fetch-gate`: the gate can be served by a dlopen'd tls-client library instead of a linked curl engine.
