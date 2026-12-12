# Impact

## Symbols

- serve_cached_image
- img_ensure_reply
- register_content

## Callers

- register_content
- reader.js init()
- serve_cached_image

## Files

- src/http/http_api_content.cpp
- src/http/http_api_content_img.cpp
- src/http/http_content_internal.hpp
- static/reader.js
- tests/test_http_img.cpp
- tests/test_routes.cpp
- tests/fixtures/golden/reader.mustache.html

## Couplings

- GET /cache/img query params plugin/slug/ch/page/ch_id
- reader.js onerror -> img_ensure_reply
- static/reader.js minify via `xmake js`
