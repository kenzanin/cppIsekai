# Tasks

- [x] 1.1 add fetch_wreq adapter (dlopen, client cache, profile map, cookie jar bridge)
- [x] 1.2 switch fetch_engine to wreq and drop the curl-impersonate/tls-client sources, xmake options and vendored libraries
- [x] 1.3 move the image fetcher onto fetch::sync (Range header, image_ua, image_referer) and delete the curl CLI subprocess plus the MangaDex exception
- [x] 1.4 remove image_engine from the manifest schema and all plugin manifests, keeping image_profile
- [x] 1.5 rewrite fetch/profile unit tests for the wreq mapper and cookie jar
- [x] 1.6 update README fetch matrix and config docs, rebuild, run the suite, smoke the live sites
