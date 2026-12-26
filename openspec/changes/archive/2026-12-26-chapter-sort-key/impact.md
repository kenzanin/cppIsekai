# Impact

## Symbols

- Store::chapters_upsert
- Store::chapters_list
- Store::chapters_fingerprint
- ChapterSeed
- ChapterEntity

## Callers

- plugin chapter parsers (Lua/JS/WASM)
- http_api_content chapters_list endpoint
- test_store

## Files

- src/store/store.hpp
- src/store/store_internal.hpp
- src/store/store_chapters.cpp
- src/store/store_core.cpp
- tests/test_store.cpp

## Couplings

- chapters table schema (ADD COLUMN sort_key)
- ChapterSeed ABI (plugin->host contract)
