# Impact

## Symbols

- handle
- search
- detail
- chapters
- pages
- genre_table
- tag_ids
- cover_url
- year_epoch
- names_of

## Callers

- plugin::Host::call
- http::api /plugin/<id>/<action>
- call_cached stale layer

## Files

- plugins_dev/lua/mangaball/main.json
- plugins_dev/lua/mangaball/main.lua
- tests/fixtures/plugins/mangaball/main.json
- tests/fixtures/plugins/mangaball/main.lua
- tests/test_plugin.cpp

## Couplings

- capability ids search, detail, chapters, pages, genres in main.json
- manifest user_agent (API 403s non-browser agents)
- manifest image_referer https://mangaball.net/
- api.mangaball.net/api/v1 path surface
- covers CDN host bulbasaur.poke-black-and-white.net
- host.text.normalize_status / date_epoch / strip_html
