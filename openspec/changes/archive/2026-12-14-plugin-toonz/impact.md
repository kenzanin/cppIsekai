# Impact

## Symbols

- search
- detail
- chapters
- pages
- genres
- cover_abs
- chapter_id

## Callers

- plugin loader (data/plugins symlink)
- /plugin/toonz/{search,detail,chapters,pages,genres}

## Files

- plugins_dev/lua/toonz/main.json
- plugins_dev/lua/toonz/main.lua
- plugins_dev/lua/toonz/common.lua
- plugins_dev/lua/toonz/search.lua
- plugins_dev/lua/toonz/detail.lua
- plugins_dev/lua/toonz/chapters.lua
- plugins_dev/lua/toonz/pages.lua
- plugins_dev/lua/toonz/genres.lua
- plugins_dev/lua/toonz/logo.png
- data/plugins/toonz (symlink)
- tests/fixtures/plugins/toonz/main.json
- tests/fixtures/plugins/toonz/main.lua

## Couplings

- host.http.fetch_body
- host.browser.call(goto|evaluate)
- host.text.normalize_status
- host.url_abs
- json.decode
- /uploads/covers/
- /uploads/chapters/
- /api/suggestions?comicId=
- /api/comics/<id>/chapters
- /api/search?q=
- /api/genres
