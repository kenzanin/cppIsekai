# Impact

## Symbols

- config::Entry
- config::Describe
- config::describe
- dgui::ConfigKnob
- dgui::config_enum
- register_admin_config

## Callers

- http::api::register_admin_config GET /config
- dgui::parse_config
- dgui::SettingsView knob table
- templates/settings_script.mustache settingsPage

## Files

- src/config/registry.hpp
- src/config/config_io_query.hpp
- src/http/http_api_admin_config.cpp
- src/dgui/view_admin.hpp
- src/dgui/view_admin.cpp
- templates/settings_script.mustache
- tests/test_config.cpp
- src/dgui/tests/test_dgui.cpp
- tests/fixtures/golden/settings.mustache.html

## Couplings

- GET /config JSON keys knobs[].options, knobs[].restart, fetch_profiles
- cache.image_format enum webp,avif,jxl,none
- log.level enum trace,debug,info,warning,error
- [plugin] fetch_profiles ini list + chrome-family fallback
- settings page restart badge on server.port
