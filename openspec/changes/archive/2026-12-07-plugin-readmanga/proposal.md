## Why

`tmp/readmanga.har` was captured against readmanga.cc and no plugin for the site existed in `plugins_dev/lua/`. The site is not WordPress Madara: it is a custom Tailwind front-end over a WordPress back-end with no AJAX chapter endpoint, 10 cards per listing page, and genre archives keyed by lowercase genre name.

## What Changes

- New Lua plugin `plugins_dev/lua/readmanga/` (manifest + single-file `main.lua` dispatcher covering search, detail, chapters, pages, genres), deployed through `data/plugins/readmanga` -> `plugins_dev/lua/readmanga`.
- Search covers `/browse?title=<q>&page=N` plus `/browse/genre/<slug>?page=N` archives; the site offers no combined title+genre filter, so a typed query wins and a bare genre selection falls back to the archive.
- Genres are read from the `/browse/genre` schema.org ItemList (93 entries) instead of a hard-coded table.
- Chapter list comes from the detail page itself (`a[data-chapter]`), fractional tokens (`27.5`) preserved as the composite chapter id.

## Impact

- No host code change: `host.http.fetch_body`, `host.re2.*`, `host.text.*` already cover every primitive used.
- Adds one plugin to the plugins page and one capability spec.