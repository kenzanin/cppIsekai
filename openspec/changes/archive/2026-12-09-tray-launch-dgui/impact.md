# Impact

## Symbols

- tray::resolve_dgui
- tray::start
- config::kEntries
- config::to_config
- main

## Callers

- tray::start
- config::resolve
- dgui::AppState

## Files

- src/tray.hpp
- src/config/registry.hpp
- src/config/config_types.hpp
- src/config/config_resolve.hpp
- src/dgui/main.cpp
- tests/test_config.cpp
- xmake.lua

## Couplings

- [tray] dgui_path
- [tray] dgui_label
- CPPISEKAI_TRAY_DGUI_PATH
- CPPISEKAI_TRAY_DGUI_LABEL
- cppIsekai-dgui argv[1] = base URL
- CPP_ISEKAI_NO_TRAY in test_config
