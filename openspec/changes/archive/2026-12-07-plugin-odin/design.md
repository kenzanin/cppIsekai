## Context

Site shape verified live 2026-12-07 (HAR + fresh curl):

- Search: `GET /?s=<q>&post_type=wp-manga`, server-rendered cards (c-tabs-item__content). Paging via `&paged=N`.
- Genre archive: `/manga-genre/<slug>/`, page 2+ is `/manga-genre/<slug>/page/N/`. Cards here use the item-default layout (page-item-detail), NOT c-tabs-item__content — both shapes share one anchor: `<a href="/manga/<slug>/" title="T"> <img src>`.
- Detail: stock Madara markup (summary_image, post-title h1, genres-content, post-status Status, description-summary > summary__content).
- Chapters: `POST /manga/<slug>/ajax/chapters/` with `X-Requested-With: xmlhttprequest` returns the same `<li class="wp-manga-chapter">` list (60 items verified). Release date is `d/m/Y` inside `<i>`.
- Pages: chapter page embeds `<img class="wp-manga-chapter-img" src=" https://cdn1...">` — note the leading space in `src`. The CDN answers 200 with or without a Referer.

## Decisions

- D1: Reuse the mangasushi module split (common/search/detail/chapters/pages/genres_action) instead of a single main.lua. The site is the same theme; the split is what mangasushi and madaradex already use, so the shape is proven and each file stays under ~60 lines.
- D2: Chapter ids are the composite `slug:chapterId` (mangasushi contract). The chapter page URL needs both halves; the bare `chapter-N` alone cannot be fetched.
- D3: `release_at` is unix seconds computed in the plugin from `d/m/Y` (host.text.date_epoch has no dotted/slashed layout). `0` when the date is missing.
- D4: Genres list is the four slugs verified to answer 200 (romance, shoujo, shounen, webtoon). Listing all of Madara's stock genres would surface 404 archive pages — a lie in the UI.
- D5: Search parses one anchor shape for both card layouts rather than two regexes; the genre archive and the search page render the same `<a href title><img src>` pair.
- D6: Pages reads `data-src` first, then `src`, and trims — the site emits a leading space in `src` which would otherwise 404 the cache fetch.
- D7: The logo is the site's own 680x267 webp centred onto a 192x192 transparent PNG, matching the other plugins' logo dimensions.