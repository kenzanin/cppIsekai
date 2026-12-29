# Impact

## Symbols

- browser::configure
- browser::call
- browser::boot_locked
- browser::shutdown
- config::to_config

## Callers

- lua host.browser.call
- js host.browser.call
- wasm host_browser_call

## Files

- src/core/browser/chrome.hpp
- src/core/browser/chrome.cpp
- src/core/browser/chrome_call.cpp
- src/core/browser/browse_backend.cpp
- src/core/config/registry.hpp
- src/core/config/config_types.hpp
- src/core/config/config_resolve.hpp
- src/main.cpp
- xmake.lua
- tests/test_browser_browse.cpp

## Couplings

- [browser] backend config key
- host.browser tool names goto/wait/evaluate/seed-jar
