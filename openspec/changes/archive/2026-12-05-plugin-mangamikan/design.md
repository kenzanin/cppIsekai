D1. Search uses the site's own JSON. `GET /quick-search?q=` returns `{data:[{slug,title,cover,status,...}]}`; parsing JSON beats scraping the HTML result grid and keeps ids exact.

D2. Detail and chapters share one fetch. Both need `/title/<slug>`, so each method fetches it independently (the host has no per-call cache for the second method) and extracts only what it needs: og:title (site suffix `· MANGAMIKAN` stripped), description, og:image, status and `/genre/` links for detail; `<li data-chapter-row data-chapter-id="N">` blocks for chapters, sorted by numeric chapter number.

D3. Chapters must return the chapter id, not just a slug. The reader calls `pages` with `{"id": "<chapter_id>"}`, and `/read/<id>` is the only page-list URL; `ch_id` is therefore emitted per chapter and parsed out of a full URL when a caller passes one.

D4. Page URLs are filtered and sorted, not DOM-ordered. The reader page embeds thumbnails and lazy placeholders alongside real pages, so only URLs containing `/mangas/` are kept, de-duplicated, then sorted by the `/p<NN>` component; DOM order alone yields duplicates and preload gaps.

D5. genres answers empty. The quick-search payload is title-only and carries no genre list, so a genre chip would be invented; the plugin returns `{ok:true,data:{}}` instead of letting the host log a missing method on every search.

D6. Status stays unknown when the page has none. The title page carries no status field at all; only the search payload does. The plugin normalizes whatever it finds through `host.text.normalize_status` and does not fabricate a value.

D7. Images need the site referer. The manifest sets `image_referer`/`user_agent`, and the host rewrites covers and pages through `/cache/img`; verified covers via `cache/img` at 200 image/webp and 0 broken pages across two chapters.