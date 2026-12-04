## Why

The host carries three overlapping HTTP paths: vendored curl-impersonate (two mutually exclusive TLS stacks that cannot coexist in one process), the Go tls-client shim, and a `curl` CLI subprocess for images. Every new site forced a choice between them, and the fallbacks leaked into 50 plugin manifests as `image_engine`.

wreq (Rust, BoringSSL) matches or beats both in one library: browser emulation across 133 profiles, chrome+firefox in the same process, one shared runtime, binary-safe bodies, per-request proxy/timeout, and a real cookie jar. Verified on the sites that forced the old split: harimanga webp 654.678 B, fanfox 205.491 B (`Range` 206), mangapill 754.465 B, dynasty 17.627 B, madaradex HTML byte-identical under chrome and firefox. `uploads.mangadex.org` was never a TLS problem: it rejects browser UAs, and wreq returns the 51.823 B JPEG with a non-browser UA.

## What Changes

- `fetch::sync` has one engine: `libwreq_ffi.so`, dlopened (`[fetch] fetch_wreq_lib`), no silent fallback.
- Delete the curl-impersonate and tls-client engines, their xmake options/targets, and `third_party/{curl-impersonate,tls-client}`.
- Image cache uses the same gate: Range via header, `image_ua`/`image_referer` as before. The `curl` CLI subprocess and the MangaDex exception are deleted.
- Cookie jars stay host-owned Netscape files: seeded into the request as a Cookie header, updated from `Set-Cookie` after each response.
- Manifest: `image_engine` is removed (50 manifests); `image_profile` remains the single per-plugin pin.
- Profiles are wreq keys; legacy curl-style names map through one table (`chrome116` → `chrome_149`, `chrome_150`/`chrome154` → `chrome_149`, `ff153` → `firefox_147`).