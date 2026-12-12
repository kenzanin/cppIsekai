# Impact

## Symbols

- plugin::host_crypto::aes_gcm_encrypt
- plugin::host_crypto::aes_gcm_decrypt (round-trip tests)

## Callers

- host plugin scan
- POST /plugins/reload
- search/detail/chapters/pages HTTP routes
- plugins: any future signed-write site (aaReq-style attestation)

## Files

- src/plugin/host_crypto.hpp
- src/plugin/lua/bindings/rest_crypto_html.cpp
- plugins_dev/lua/mkissa/main.json
- plugins_dev/lua/mkissa/main.lua
- plugins_dev/lua/mkissa/common.lua
- plugins_dev/lua/mkissa/search.lua
- plugins_dev/lua/mkissa/detail.lua
- plugins_dev/lua/mkissa/chapters.lua
- plugins_dev/lua/mkissa/pages.lua
- tests/fixtures/plugins/mkissa/main.json
- tests/fixtures/plugins/mkissa/main.lua
- tests/test_plugin.cpp
- tests/test_vrf.cpp

## Couplings

- plugins_dev/lua/mkissa/*
- src/plugin/host_crypto.hpp (aes_gcm_encrypt core)
- src/plugin/lua/bindings/rest_crypto_html.cpp (marshal)
- tests/fixtures/plugins/mkissa/*
- tests/test_plugin.cpp
- tests/test_vrf.cpp
