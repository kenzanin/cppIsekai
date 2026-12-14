## Decisions

- D1 godacomic chapter ids are "<mid>:<cs>": the reader fragment endpoint (/chapter/getcontent) needs both the manga id and the content id, and neither alone is unique across series. The id crosses the host as a title key, so the separator is ':' rather than '/'.
- D2 godacomic reads its chapter list from /manga/get?mid=<mid>&mode=all, not from the detail page: /manga/<slug> prints no chapter list at all, and the "recent" fragment stops at 50 rows where the full list carries 117.
- D3 godacomic release_at is always 0. The chapter rows print "May 17" / "Oct 25" with no year, so any epoch would be a guess; the host's strptime layouts cannot place it and no year is derivable.
- D4 godacomic reader images come from img data-src, minus the /comk/offer/ promo banner; each page repeats in a <noscript> twin, so urls are deduplicated.
- D5 godacomic tag chips keep their href slug (from /allmanga/), because the printed label is not a reliable slug: "Martial Arts" is /manga-tag/martial-arts while a stale /manga-tag/martialarts also exists.
- D6 linkmanga search uses the site's own autocomplete feed (/wp-admin/admin-ajax.php, action=wp-manga-search-manga) which answers JSON to plain curl, and falls back to the Cloudflare-gated SERP (browser path) for covers, the heading count and the pager.
- D7 linkmanga HTML paths (/manga/*, /?s=, /manga-genre/*) are Cloudflare-challenged for every fetch engine; fetch_html() tries curl then falls back to the app browser (mangakakalot pattern), which clears the challenge in ~2 s and returns ready DOM.
- D8 linkmanga reader page srcs print with leading tabs/newlines inside the attribute ("\n\t\t\thttps://..."), so they are trimmed; the uploads host answers plain curl with 200 image/jpeg and needs no referer.
- D9 linkmanga chapter numbers come from the printed label, never the href: "chapter 1 - Lloyd wants to become a Soldier" is chapter 1, and the href tail (ch-001) is a site-minted slug that does not always track the number.
- D10 linkmanga genre taxonomy comes from the advanced-search panel's genre[] checkboxes; the browser-serialized DOM drops the " />" self-close that the served HTML prints, so the pattern accepts both shapes.

## Verification

- godacomic live: search dungeon p1 = 30 cards / total 131 / pages 5; tags=Isekai = 18 cards / pages 61; detail 00-isekai-meikyuu-de-harem-wo = name+Ongoing+10 tags+author+synopsis; chapters = 117 rows 0..100; pages 94:51872 = 42 urls; /api/pages/godacomic/00-isekai-meikyuu-de-harem-wo/1 = 200 with prev/next ids.
- godacomic images: s3-nl-01 mirror (200 image/webp) served through /cache/img as AVIF 147 KB. The f03-wt mirror answers Cloudflare 504/403 from this host, so older chapters' f03 urls are a known gap (the site rotates mirrors per release).
- linkmanga live: search isekai = 10 cards / pages 2, page 2 = 10 more; detail isekai-demo-bunan-ni-ikitai-shoukougun-2 = name+Ongoing+5 genres+Antai+synopsis; chapters = 54 rows 1..40.2 with 2026-12-10 epochs; pages = 43 urls; genres = 36 names; /api/pages/linkmanga/.../1 = 200; /cache/img page 1 = 200 AVIF 33 KB.
- test_plugin: 53 assertions across the two cases, full xmake test 24/24 green.