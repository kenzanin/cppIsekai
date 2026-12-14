# Tasks

- [x] 1.1 1. Bound the /cache/img fetch timeout to a short constant in makeCurlFetcher
- [x] 1.2 2. Skip the honest/plain retry when the first attempt has a transport error
- [x] 1.3 3. godacomic pages(): dead mirror + no fallback returns empty data
- [x] 1.4 4. Test: image fetcher transport error issues one call (seam in test_http_img)
- [x] 1.5 5. Test: plugin fixture seam covers the dead-mirror-empty decision
- [x] 1.6 6. Heal stored dead godacomic rows and clear its api_cache
- [x] 1.7 7. Build, run xmake test, live-verify the reader no longer hangs
