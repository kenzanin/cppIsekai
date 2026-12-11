# Impact

## Symbols

- handle
- search
- detail
- chapters
- pages
- cover_url
- listing
- rows_of
- last_page_of

## Callers

- plugin::Host::call
- http::api /plugin/<id>/<action>
- call_cached stale layer

## Files

- plugins_dev/lua/manga-doom/main.json
- plugins_dev/lua/manga-doom/main.lua
- tests/fixtures/plugins/manga-doom/main.json
- tests/fixtures/plugins/manga-doom/main.lua
- tests/test_plugin.cpp

## Couplings

- capability ids search, detail, chapters, pages, genres in main.json
- host.re2 RE2 syntax with (?s)
- host.text.normalize_status / date_epoch / chapter_num / strip_html
- manifest image_referer https://manga-doom.com/
- s16 CDN host 9giiu0g54k8c.redirectto.cc
