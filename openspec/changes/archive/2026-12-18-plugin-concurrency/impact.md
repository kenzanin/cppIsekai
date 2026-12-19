# Impact

## Symbols

- plugin::Runtime
- plugin::scan_dir
- plugin::Host::call
- Manifest::concurrency

## Callers

- Host::call
- Host::enrich

## Files

- src/plugin/plugin_internal.hpp
- src/plugin/plugin_load_scan.cpp
- src/plugin/plugin_call.cpp
- tests/fixtures/plugins/parallel/main.json
- tests/fixtures/plugins/parallel/main.lua
- tests/test_plugin.cpp

## Couplings

- manifest key 'concurrency'
- runtime 'lua' sandbox _G re-execution is safe (stateless entry scripts)
