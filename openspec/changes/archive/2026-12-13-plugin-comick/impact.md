# Impact

## Symbols


## Callers

- none: plugin files are data, not code symbols in the graph; the host scans them at load

## Files

- plugins_dev/lua/comick/main.json
- plugins_dev/lua/comick/main.lua
- plugins_dev/lua/comick/logo.png
- tests/fixtures/plugins/comick/main.json
- tests/fixtures/plugins/comick/main.lua
- tests/test_plugin.cpp
- data/plugins/comick

## Couplings

- ABI envelope {ok,data|error}
- chapter id round-trip through /api/pages
- image_referer manifest key
- manifest user_agent pin
