## Context

Strapi v5 content API. Every reply is `{data, meta}`; `meta.pagination` carries
`page, pageSize, pageCount, total`. The reference title (documentId
`gq9zi3f1ll1xbc04y7hlctyz`) has 71 chapters over 1 page of 100.

## Decisions

### D1 — The API key lives in `main.json` params

`params.api_key` holds the `X-API-Key` the site's own bundle ships. The plugin
reads it via `host.plugin.param` and sends it as a header; rotating it is a
manifest edit, not a code edit. The site's public pages need no auth for covers
(`strapi.kappabeast.com/uploads/...` answers 200 with no key), so only the
content API carries it.

### D2 — Resolve the title before listing chapters

The site's routes key titles by slug (`/series/:slug`), but `/chapters` filters
on the manga's `documentId`. The site's client tries `filters[slug][$eq]` first,
then `filters[documentId][$eq]`; the plugin does the same, so a saved id of
either shape keeps working. Chapter listing then filters on the resolved
`documentId`.

### D3 — Pages are an HTML parse, and the width segment is rewritten

Chapters ship `htmlContent`, a blob of blogger `<div class="separator"><a><img>`
blocks; `pages` has no rows (`populate[pages]` returns null). The plugin
extracts `src="..."` in document order and rewrites `/s<w>/` to `/s0/`, which is
exactly what the site's reader does (`V4` in `index-Bm8rQ2LQ.js`): measured, the
`/s400/` thumbnail is 41 KB and the `/s0/` original 1.4 MB.

### D4 — Genres are derived, not fetched

There is no category endpoint (`/api/categories` is 404). The site's own filter
lists the categories carried by the titles, so `genres` unions `category[].name`
across `/mangas?pagination[pageSize]=200` and sorts. 27 names for 23 titles.

### D5 — Chapter id is the chapter documentId

The reader passes the chosen release back as `ch_id`; that must be the value
`pages` accepts. Chapter `documentId` is the API's own key for
`/chapters?filters[documentId][$eq]`, so it is the id. The numeric `id` column
also works but is not stable across content rebuilds.