## Why

The three theme engines shipped in `plugin-theme-engines` worked at the ABI level (search/detail/chapters/pages all answered), yet every title was unusable from the UI:

1. **SoloManga minted `id = "/"`.** `valid_title_pair` rejects `/`, so `/api/detail/<plugin>/<id>` and `/view/manga/<plugin>/<id>` answered `404 unknown title` for all six sites while the plugin-level endpoints stayed green. The old `/` slug also left an orphan row in `saved_manga`.
2. **The search grid showed empty covers for MangaCatalog sites.** `search()` returned `cover = ""` because the sites have no listing page carrying cover images; only `detail()` can read `og:image`.
3. **Kaiji's arc offsets never applied.** The href capture kept the dash before `chapter` (`tobaku-hakairoku-kaiji-`), so no manifest key matched and four arcs collided on chapter 1 (765 rows, 462 distinct numbers).
4. **The search page flagged every genre-less plugin as errored.** `loadGenres()` called `/plugin/<id>/genres` unconditionally; 54 plugins have no such capability, so the Plugins page showed them red with `unknown method genres` after a single search visit.

## What changes

- SoloManga derives a filesystem-safe slug from the manifest title and returns it as the title key everywhere; `search()` also fetches the site's `og:image` once so the grid has a cover.
- The arc capture trims its trailing dash before the manifest lookup.
- All three engines answer `genres` with an empty list (harmless for a site with no taxonomy).
- The search page probes `genres` only when the plugin advertises the capability, so a genre-less plugin is never recorded as errored.

## Non-goals

- No new sites. Coverage stays at 22 manifest-only plugins.
- No change to the host: `valid_title_pair` keeps rejecting `/`, which is the correct guard.