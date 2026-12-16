# Impact

## Symbols

- plugin::FetchDefaults
- plugin::fetch_sync
- fetch::Request
- fetch::engine_fetch
- fetch::resolve_profile

## Callers

- src/plugin/lua/bindings/http.cpp
- src/plugin/js/bindings/http.cpp
- src/plugin/wasm/wasm_imports.cpp
- src/http/http.cpp

## Files

- src/plugin/fetch_defaults.hpp
- src/plugin/plugin_internal.hpp
- src/plugin/plugin_load_scan.cpp
- src/plugin/http_client.cpp
- src/fetch/fetch.hpp
- src/fetch/fetch_engine.cpp
- src/fetch/fetch_engine.hpp
- tests/test_fetch.cpp

## Couplings

- [fetch] engine ini key
- manifest keys fetch_profile / user_agent / tls_client
- client cache key engine\x1fprofile\x1fjar\x1fproxy
