## Why

`tmp/odin.har` was captured against www.odinscans.com and no plugin for the site existed in `plugins_dev/lua/`. Odin Scans runs WordPress Madara — the same theme as mangasushi/madaradex — so the runtime contract is already proven; only the site-specific selectors and its d/m/Y chapter dates differ.

## What Changes

- New Lua plugin `plugins_dev/lua/odin/` (main.json + main.lua dispatcher + per-action modules, mangasushi layout) covering search, detail, chapters, pages, genres.
- Deployed through the standard `data/plugins/<site>` symlink; logo served from `/plugin/odin/logo`.
- Genre archives limited to the four slugs the site actually serves (romance, shoujo, shounen, webtoon); Madara's stock genre paths 404 here.

## Impact

- No host code change: every primitive used (host.http.fetch_body, host.re2.*, host.text.*, host.html.attr) already exists.
- Adds one plugin to the plugins page and one capability spec.