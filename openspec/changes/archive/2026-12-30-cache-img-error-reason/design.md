# Design

## Decisions
- D1: Plumb a small `ImgError` (code, detail, http_status) out of cache/fetch instead of guessing from nullopt. `makeCurlFetcher` captures transport timeout/error, upstream status, and challenge/non-image detection; `cache::Cache::img_ensure` fills context/plugin-disabled/store failures.
- D2: `/cache/img` returns JSON error body on failure plus headers `X-Img-Error` and `X-Img-Error-Detail` (URL-encoded/safe ASCII) so both UI fetch() and curl can read it. Status codes: 504 timeout, 502 upstream/bad response/challenge, 403/404 upstream as-is when meaningful (404 kept for missing), 409 plugin disabled, 400 missing context, 500 store/transcode.
- D3: Hotlink refresh trigger remains on missing-image failures (404/502/504) where URL may be stale; not on plugin-disabled/missing-context.
- D4: Reader UI catches image load error, fetches the same URL, renders reason box with copy button; no layout change for successful images.

## Questions and answers
- Q: Can UI read error from `<img>`? A: No, JS fetches the URL after error to read JSON/headers.
