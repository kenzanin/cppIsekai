# Impact

## Symbols

- img_looks_image
- http::makeCurlFetcher

## Callers

- http::makeCurlFetcher image fetch lambda
- tests/test_http_img.cpp

## Files

- src/http/img.hpp
- src/http/http.cpp
- tests/test_http_img.cpp

## Couplings

- img_looks_image(200, "text/html") must stay false
- reimanga #bytes= fragment range GET on .rpk returns 206 application/octet-stream with RIFF/WEBP bytes
- img_looks_image 2-arg call sites
