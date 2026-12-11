## Decisions

D1 - listing rides /api/browse, not /api/search. search?q= caps at 8 relevance hits with no paging; browse?q=&page=&limit= returns {items,total,page,pages} and accepts a comma-joined tags= filter. The plugin maps the host window onto browse pages.

D2 - browse `page` is a fixed 36-row block and `limit` only truncates a block (page=2&limit=12 starts where page=2&limit=36 starts; limit>36 answers {"error":"bad"}). So the plugin fetches whole 36-row blocks and slices the host window out of them: start=(page-1)*limit, first=floor(start/36)+1, last=floor((start+count-1)/36)+1, offset=start-(first-1)*36. Never passes the host limit upstream.

D3 - detail is /api/titles?ids=<id> (title, altTitle, cover, status, year, authors, artists, tagNames, addedAt) plus the manga page's application/ld+json ComicSeries blob for the description and startDate. The RSC payload repeats the same fields but the JSON-LD is one balanced object, so host.text.json_blob(html, "application/ld+json") decodes it directly.

D4 - chapters ride /api/chapters/<id>, which already returns full ids (mangaId~x~hash~chNNNN) plus `alt: true` on duplicate releases of the same number (Overgeared: 750 rows, 304 alt). Dedupe by number preferring the non-alt row, sort ascending; the id is passed back verbatim as the chapter key.

D5 - pages are derived: the reader page /read/<chapterId> carries "chapter":{...,"pages":N}; page URLs are img.toonkotsu.com/api/page/<chapterId>/data/<i> for i in 0..N-1 (data/N is a 404). Some pages answer image/svg+xml wrapping a base64 AVIF; vips decodes both, so the host transcode path needs no special case.

## Verification

Hermetic: page-window mapping, chapter dedupe+order, page URL build. Live: search/detail/chapters/pages through the daemon, cover and page through /cache/img.