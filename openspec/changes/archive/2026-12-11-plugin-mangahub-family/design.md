## Decisions

D1 - Six new plugins, one shared engine. main.lua is `require("mangahub")`; main.json carries source_id plus the site's graphql url. No engine copy per site -- the lib already parameterizes source_id, site_url, api, img_cdn, thumb_cdn (plugin-lua-contract: shared libs resolve via plugins_lib).

D2 - Only live members ship. mangahere.onl (mh01), mangareader.site (mr01) and mangapanda.onl (mr02) answer `Cannot read properties of undefined (reading 'mangaID')` from upstream for every query (their search SQL is broken at the source), so they stay out until the operator fixes them. mangahere.onl at least serves rows but every detail/chapter/pages call errors.

D3 - Page blobs are plain JSON today, not `enc:v1`. /api/chapter-crypto answers `chapter_crypto_disabled` on all six members, so the encrypted branch in the lib stays dormant but untouched (it is the documented path for when the site re-enables it).

D4 - Chapters mint `<slug>:chapter-<n>` and pages parse it back. JSON decode hands integral numbers back as floats, so the id must be formatted with %d (the mangabay float-id incident); legacy "1.0" tails are repaired on read.

D5 - Images ride the family CDNs: covers `thumb.mghcdn.com/<prefix>/<file>` (prefix comes per-source: mf/, mh/, mn/), pages `imgx.mghcdn.com/<p><file>`. Both answer 200 without a Referer, so no image_referer pin is needed.

D6 - Search pages at 30 rows, the GraphQL `offset` is (page-1)*30, and the host limit is applied locally (the API returns a fixed 30-row page).

## Verification

Live, per site, through the daemon: search (total/pages/first row), detail (name/status/14 tags/897-char description/authors), chapters (204, ascending from 0), pages (12 urls), logo (200 image/png), cover and page 1 through /cache/img (200 image/avif). Hermetic: the chapter-key round-trip fixture.