# Impact

## Symbols

- makeCurlFetcher
- cache::Fetcher
- godacomic pages()
- img_split_fragments

## Callers

- /cache/img route
- cache::Cache::img_ensure
- dgui ReaderView::load

## Files

- src/http/http.cpp
- plugins_dev/lua/godacomic/pages.lua
- tests/fixtures/plugins/godacomic/main.lua
- tests/test_http_img.cpp
- tests/test_plugin.cpp

## Couplings

- fetch::Request.timeout_ms
- fetch::Result.error
- chapter_pages
- api_cache
- plugin_state ch:*
