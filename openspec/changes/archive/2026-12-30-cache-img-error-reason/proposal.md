# cache-img-error-reason

## Why
`GET /cache/img` collapses all failures into a bare 404 with an empty body. The web reader shows a broken image and gives no clue whether the source site is down, the image was blocked by Cloudflare/challenge, or the app's own fetch timeout (8s) fired. Debugging requires log access.

## What
- Return a structured, copyable error reason for `/cache/img` failures (HTTP status + headers + JSON body).
- Show the failure reason in the reader UI with a copy button.
- Classify causes: app timeout/transport error, upstream HTTP error, Cloudflare/challenge/non-image response, plugin disabled, missing placement context, store/transcode failure.

## Scope
- Server: `src/core/cache/cache_img.cpp`, `src/core/img.hpp`, `src/transport/http/http.cpp`, `src/transport/http/http_api_content.cpp`.
- UI: `src/ui/web/templates/reader.mustache` (and reader script as needed).
- Tests: `tests/test_http_img.cpp` (+ cache test adjustments if signature changes).
