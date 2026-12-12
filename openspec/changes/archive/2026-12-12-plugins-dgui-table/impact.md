# Impact

## Symbols

- PluginEntry
- parse_plugin_entries
- PluginsView::render
- open_url

## Callers

- render_content case View::Plugins (src/dgui/main.cpp)

## Files

- src/dgui/view_admin.hpp
- src/dgui/view_admin.cpp
- src/dgui/app_state.hpp
- src/dgui/tests/test_dgui.cpp

## Couplings

- REQ-DGUI-37 resync latch in PluginsView::render
- REQ-DGUI-40 clip_text (reuse)
- /api/plugins envelope shape (parse_plugin_entries)
- LibraryView::filter_plugin (existing filter entry point)
- tray.hpp fork+execlp xdg-open pattern (reused for open_url)
