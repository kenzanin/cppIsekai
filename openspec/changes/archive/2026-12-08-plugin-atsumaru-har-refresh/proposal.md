# plugin-atsumaru-har-refresh

Re-align the Atsumaru plugin with the site as captured in tmp/atsumaru.har (2026-12-08).

## Why

Nothing was broken: all four endpoints still answer in the shapes the plugin parses. But the site's own queries moved on. Its Typesense search now also searches `acronyms` with per-field weights, a typo budget and a base filter that drops hidden and zero-view rows; its detail payload tags each author entry Author or Artist and carries `released` in epoch ms. The plugin ignored all four: acronym searches found 3 instead of 9, hidden rows surfaced, a person credited both ways was listed twice (ONE PIECE had Eiichirou Oda twice) and release_at was always 0.

## What

- search: mirror the site's query params and its base filter `views:>0 && hidden:!=true`, genre filters still appended.
- detail: split `authors[]` by `type` into authors/artists; release_at from `mangaPage.released`.
- Fixture test for the credit split and the epoch conversion.

Out of scope: the home-feed endpoints (/api/home2/*), comments and lists -- the plugin has no capability for them.