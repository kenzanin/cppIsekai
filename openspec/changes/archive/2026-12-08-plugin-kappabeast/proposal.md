# plugin-kappabeast

Add a KappaBeast source plugin (`plugins_dev/lua/kappabeast/`) driven by the
captured `tmp/kappabeast.har` session.

## Why

KappaBeast is a Strapi-backed manga site: the browser app talks to
`api.kappabeast.com/api/content` with an `X-API-Key` header, not to scraped
HTML. The HAR shows the whole contract (mangas, chapters, home-page,
editors-pick), and the site's own bundle (`index-Bm8rQ2LQ.js`) shows the exact
query shapes and the page-url rewrite it performs. Porting it gives the library
a clean JSON source with 23 titles and 71 chapters on the reference title.

## What

Five methods, all JSON:

- `search` — `/mangas` with `filters[title][$containsi]`, optional
  `filters[category][name][$in][i]` per tag, page/pageSize pagination.
- `detail` — resolve the title (slug first, then documentId), return name,
  description, cover (the `large` format), normalized status, category names.
- `chapters` — resolve to documentId, then `/chapters` filtered on
  `filters[manga][documentId][$eq]`, `sort[0]=number:asc`, paged 100 at a
  time; each entry's `id` is the chapter documentId (the `ch_id` the reader
  passes back), `release_at` the epoch of `publishedAt`.
- `pages` — one `/chapters?filters[documentId][$eq]` returning
  `htmlContent`, from which blogger `<img src>` urls are extracted in
  document order and `/s<w>/` rewritten to `/s0/`.
- `genres` — the union of categories across all titles (the site has no
  genre endpoint), sorted.

## Constraints

- Chapters carry no page array; `pages` is an HTML parse, not JSON.
- Page urls are absolute blogger links; covers are relative Strapi paths that
  must be prefixed with `https://strapi.kappabeast.com`.
- The API key is a manifest param, not a hardcoded literal.
- `category` is absent on 10 of 23 titles; `tags` is then empty, not invented.