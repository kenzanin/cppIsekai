# Impact

## Symbols

- search.lua handle
- detail.lua handle

## Callers

- none: plugin handlers are invoked by the host ABI dispatch (src/plugin), not by other Lua code

## Files

- plugins_dev/lua/atsumaru/search.lua
- plugins_dev/lua/atsumaru/detail.lua
- tests/fixtures/plugins/authorcredits/main.lua
- tests/test_plugin.cpp

## Couplings

- Typesense filter_by grammar
- api_cache rows keyed by params hash
