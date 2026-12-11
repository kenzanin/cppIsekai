## D1 — The title key is a slug, derived once at load

`SLUG = title:lower():gsub("[^%w]+","-"):gsub("^%-+",""):gsub("%-+$","")` runs at load, so `search`, `detail` and the host's cache-layout directory all agree. It replaces the old `/` which was never a valid title key.

## D2 — Covers are memoized, not fetched per search row

`detail()` writes `cover:<slug>` into `plugin:storage` and `search()` reads it back. The alternative (fetching N title pages inside `search`) would turn a 18-row grid into 18 requests; the alternative (leaving `cover` empty) leaves the grid blank. A cold grid shows empty covers until the title is opened once — acceptable, and it self-heals.

## D3 — The arc capture is trimmed, not re-regexed

`href:match("/manga/(.+%-)chapter%-")` yields `tobaku-hakairoku-kaiji-`; `gsub("%-$","")` gives the manifest key. A second pattern (`/manga/(.-)%-chapter%-%d`) was the original intent but never fired because the first pattern matched. Trimming keeps one capture.

## D4 — The genres probe is capability-gated in the template, not stubbed in the host

The host has no capability check on `/plugin/<id>/genres` (it is a debug passthrough). The page is the only caller that probes unconditionally, so the guard lives there. Stubbing `genres` in every lib would have hidden the real defect (54 plugins flagged errored) rather than fixed it.