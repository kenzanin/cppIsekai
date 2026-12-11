# Impact

## Symbols

- handle(req)
- methods.search/detail/chapters/pages

## Callers

- src/plugin/plugin_call.cpp Host::call
- src/http/http_api_title.cpp call_cached

## Files

- plugins_dev/lib/solomanga.lua
- plugins_dev/lib/mangacatalog.lua
- plugins_dev/lib/monochrome.lua
- plugins_dev/lua/<22 new site dirs>/main.json+main.lua
- tests/fixtures/plugins/theme-engines/main.json
- tests/fixtures/plugins/theme-engines/main.lua
- tests/test_plugin.cpp

## Couplings

- manifest params keys: site_url, manga_title, chapter_selector, image_hosts, arc_offsets, titles, api_url
- chapter id shape: Monochrome '~'-joined quartet
- data/symlink farm data/plugins/<id> -> ../../plugins_dev/lua/<id>
