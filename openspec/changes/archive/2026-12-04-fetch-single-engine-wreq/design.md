## D1 — one engine, dlopened

`fetch_wreq.cpp` mirrors the old shim adapter: `dlopen(RTLD_NOW|RTLD_LOCAL)` once, symbols resolved with `dlsym`, no `dlclose`. Missing library or missing symbol is a hard error naming `fetch_wreq_lib`, same contract as before. No compile-time link to the Rust library: the build stays `xmake -y` with no Rust toolchain.

## D2 — client cache keyed by (profile, jar)

`wi_new` builds a client; the FFI shares one tokio runtime across clients. Cache key = profile + `\x1f` + jar path, guarded by one mutex. A new client seeds its jar from the Netscape file; every response merges `set_cookie` back into that file. Isolation stays per plugin because the jar path is per plugin.

## D3 — host-owned cookie jar, not the FFI jar dump

`wi_cookies_dump_pairs` returns `{url, set_cookie}`; reconstructing Netscape domains/paths from it is lossy and rewrites session cookies. Instead the host reads its own file (domain/path/secure/expiry/name/value), sends one `Cookie` header, and merges `Set-Cookie` attributes back. One owner, no jar drift, and `scripts/refresh-rco-cookie.py` keeps working.

## D4 — profile mapping is explicit, unknown keys fail loudly

`wreq_profile()`: exact `family_rest` keys pass through (`chrome_131`, `firefox_147`, `safari_ios26`), legacy curl names map via a small table, empty → `chrome_149`. A key the library rejects surfaces the FFI error; no silent downgrade to a different family.

## D5 — delete the image escape hatches

`image_engine` existed only to pick between the three engines, so it goes. `image_profile` survives: harimanga pins `chrome150` (mapped to `chrome_149`), madaradex `chrome_150`. Range requests become a `Range` header on the same request. The MangaDex CDN keeps `image_ua: curl/8.21.0`; with wreq that returns the JPEG.

## D6 — renderers unchanged

`lightpanda`/`obscura` remain GET-only JS renderers (`profile` string dispatch in `fetch::sync`), unrelated to the transport swap.

## Risks

Newer default profile (`chrome_149` vs `chrome_120`) can change site behaviour; all pinned sites are re-checked live after the switch. Cookie migration: existing Netscape jars are read as-is; no format change.