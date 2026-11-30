# goIsekai -> cppIsekai plugin adaptation — FINAL

Contract: the 8 goIsekai sources. Status per 2026-11-29 04:00.

## Green (verified end-to-end via daemon :8090)
- mangaread, mangakatana, mangasushi, mangafire, mangabuddy  (pre-existing, search verified)
- mangadex, mangapill, ksgroupscans, kunmanga_online, komix_to, mangafreak (this pass; mangafreak ported from goIsekai Lua, all 4 methods green)

## Green (2026-11-30, rework)
- mangakakalot — the .com/.to family is dead (301 -> parked domain). Live host is www.mangakakalot.gg, where Cloudflare
  challenges ONLY the HTML paths (/manga/*, /search/*); the root and /api/* answer plain curl. Plugin = curl first,
  real-Chrome fallback (host.browser goto+wait+outerHTML) for the challenged pages. Chapters come from
  /api/manga/<slug>/chapters (JSON), chapter pages from mangagoku.com, images from img-r1.2xstorage.com.
  Verified: search 20 hits, detail (name/author/status/cover/7 tags/desc), chapters 24.1..1, pages 20.

## Upstream audit (2026-11-30): every goIsekai plugin vs this tree
| goIsekai | here | state |
|---|---|---|
| mangatown | plugins_dev/js/mangatown | already ported (JS runtime), search green |
| mangzio | plugins_dev/js/mangzio | already ported (JS runtime) |
| bato1 | bbato (bato1.co.uk) | already ported |
| comicasura_odin | comicasura | already ported |
| mangakakalot | plugins_dev/lua/mangakakalot | **ported today, 4/4 green** |
| onisaga | - | source obsolete: site redesigned (/title/<slug>, /read/<slug>/<id>, hashed CSS, virtualized chapter list, signed media URLs, CF on every path). Needs a fresh scraper, not a port. |
| reimanga_net | - | upstream wasm; site is a Next.js app, guessed /manga|/series|/browse all 404. Fresh discovery needed. |
| roliascan | - | upstream Go .so; listings/search are client-rendered (no cards in HTML, form action=""), no /api/*. Fresh discovery needed. |
| zeroscann | - | DEAD: zeroscann.com is a 114-byte lander stub (`/lander` redirect). |
| fenyk | - | DEAD: 530 from the edge. |

## Parked (outside contract, partial)
- madarascans — search/chapters/detail parsers proven against live HTML (series/<slug>, -chapter-N/); pages blocked: violet/ts-reader loads images via JS. Resume by reading the theme's reader bundle for the images endpoint.
- onisaga — 403 CF bot-check, preflight only.
- roliascan/zeroscann/mangatown/mangapark — not started (out of contract).

## Gotchas (persisted to anam)
- host.http NEEDS user_agent or 403.
- /plugin/* responses are stale-cached: POST /plugins/cache-clear after every lua edit.
- mangafreak: ww3 host, /Find/<q_underscored>, chapter ids "SLUG:Read1_...", images img#gohere.
- mangakakalot: .gg Cloudflare is PATH-scoped, not site-wide. browser seed-jar does NOT satisfy curl (the 403 kept);
  in-page outerHTML via host.browser is the working path. `goto` is a Lua keyword -> `out["goto"]`, never `out.goto`.
