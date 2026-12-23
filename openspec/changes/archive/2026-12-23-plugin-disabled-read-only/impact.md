# Impact

## Symbols

- plugin_quiet
- Cache::img_ensure
- Cache::set_img_enabled
- pick_pages_source

## Callers

- call_cached
- GET /api/pages

## Files

- src/core/stale.hpp
- src/cache/cache.hpp
- src/cache/cache_img.cpp
- src/http/http_api_content.cpp
- src/main.cpp
- tests/test_cache.cpp
- tests/test_plugin.cpp

## Couplings

- plugin disabled (no new connection)
- plugin_enabled
