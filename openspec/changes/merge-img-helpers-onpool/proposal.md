# merge-img-helpers-onpool

## Why
`looks_like_challenge_html()` and `url_host()` are duplicated in `src/transport/http/http.cpp` and `src/core/cache/cache_img.cpp` after the cache-img error work. `http::on_pool()` is a redundant forwarder over `core::on_pool()`.

## What Changes
- Extract shared `url_host()` and `looks_like_challenge_html()` helpers into `src/core/img.hpp` and reuse from cache/http.
- Remove `http::on_pool()` wrapper; route code uses `core::on_pool` (or keeps one spelling via alias only where needed).

## Impact
- Pure refactor, no behavior change.
- Touches `src/core/img.hpp`, `src/core/cache/cache_img.cpp`, `src/transport/http/http.cpp`, `src/transport/http/http_routes.hpp`, and route call sites if needed.
