# cache-layout Specification

## Purpose
Defines the on-disk cache layout: plugin-addressed structured storage keyed by the plugin
display-name namespace, recursive LRU eviction, the legacy purge-once path, the namespace
cutover, reader worker structured writes, and the CBZ export route.

## Requirements

### Requirement: Plugin-addressed structured layout
The host SHALL store cover images at `data/cache/img/<ns>/cover/<sha1-16>[-<ratio>].<ext>` and
page images at `data/cache/img/<ns>/manga/<slug>/ch<NNN>/p<NNN>.<ext>` with zero-padded chapter
and page numbers, so lexicographic filename order equals reading order.

`<ns>` SHALL be the plugin **namespace**: the filesystem-safe slug of the plugin's display name,
falling back to the plugin id when the display name is absent or has no slug-able characters.
The namespace SHALL NOT be the plugin id whenever the display name yields a slug. Two plugins
whose display names slugify to the same value SHALL share one namespace directory.

Setting (or changing) a plugin's display name SHALL change its namespace, and therefore start
a fresh cache directory; cached files SHALL NOT be migrated between namespaces.

`<slug>` SHALL be a filesystem-safe lowercase manga slug; two manga whose slugs collide SHALL
be disambiguated by suffixing the numeric ending of the manga id, so paths stay unique without
a DB lookup.

Every file under `data/cache/img/` SHALL live inside a namespace directory. The img pool SHALL
NOT carry a context-free sha fallback: the stale-layer `api/<sha>.json` pool is unaffected.

Every consumer that composes an `img/` path — the page/cover writers, the extension-free hit
lookup, the cache-full probe and the CBZ export — SHALL resolve `<ns>` through the cache's
namespace resolver, so one definition of where a plugin's files live governs all of them.

#### Scenario: Display name keys the directory
- **WHEN** a plugin with id `atsu` and display name `Atsu.moe Reader` caches a page
- **THEN** the file lands under `data/cache/img/atsu-moe-reader/manga/<slug>/...`, not under
  `data/cache/img/atsu/`

#### Scenario: Id is the fallback namespace
- **WHEN** a plugin's display name is blank, or contains no slug-able characters
- **THEN** its cache directory is keyed by the plugin id

#### Scenario: Id change keeps the cache
- **WHEN** a plugin is re-installed under a different id or folder with the same display name
- **THEN** the existing cached covers and pages keep serving, because the namespace did not
  change

#### Scenario: Zero-pad ordering
- **WHEN** ch1..ch12 pages are populated
- **THEN** `ls data/cache/img/<ns>/manga/<slug>` yields `ch001..ch012` in reading order, and
  `ls ch001` yields the page files in page order

#### Scenario: Cover overwrite on refetch
- **WHEN** a manga cover is fetched a second time for the same slug
- **THEN** the same `cover/<sha1-16>-*.` file is replaced, not duplicated

### Requirement: Recursive eviction over the tree
The LRU evictor SHALL walk the full `data/cache/` tree (any depth, any of the three pools) and
evict the least-recently-used whole files across the whole tree, not per pool. The
`cache_max_mb` knob SHALL remain the single cap.

#### Scenario: Eviction ignores layout depth
- **WHEN** the tree mixes `img/`, `api/` and nested `<ns>/<slug>/chNNN/pNNN` files
- **THEN** eviction picks the least-recently-touched file and the rest remain; boot records
  the purge

### Requirement: One-time purge on first run after upgrade
On the first boot after an upgrade, the host SHALL replace a v1-style flat `img/` tree with
the structured layout and record the purge in the boot log. No v1 subpool directories SHALL
remain.

#### Scenario: First boot upgrade
- **WHEN** the host boots for the first time with only v1-style flat `img/` packages
- **THEN** `img/` entries are replaced by the structured layout; no v1 subpool dirs remain,
  and the boot log records the purge

### Requirement: Reader worker writes the structured path
The reader prefetch worker SHALL write page images only into
`data/cache/img/<ns>/manga/<slug>/ch<NNN>/p<NNN>.<ext>`, using the plugin/slug/chapter context
it was nudged with. A nudge without plugin, slug or chapter number SHALL be dropped: nothing
is fetched and no file is written, because the img pool has no context-free slot.

#### Scenario: Window write lands structured
- **WHEN** the worker prefetches page 2 of chapter 3 for mangadex/slug-X
- **THEN** the file appears at `data/cache/img/<ns>/manga/slug-X/ch003/p002.<ext>` and a fresh
  `GET /export/cbz?plugin=mangadex&slug=slug-X` includes it

#### Scenario: Nudge without context is dropped
- **WHEN** the reader position carries no chapter number, so the nudge has no placement context
- **THEN** the worker fetches no page and creates no file under `data/cache/img/`

### Requirement: No context-free image writes
`GET /cache/img` SHALL answer 404 without fetching when the request carries neither `cover=1`
nor a complete page context, and SHALL store nothing. Cache access SHALL never create a file
directly under `data/cache/img/`; that rejection replaces the old sha-pool fallback.

#### Scenario: Bare url is refused
- **WHEN** `GET /cache/img?url=<any>` arrives with no cover flag and no plugin/slug/chapter/page
- **THEN** the answer is 404 and the fetcher is not called

#### Scenario: Pool root stays free of files
- **WHEN** a session runs several context-free image requests
- **THEN** `data/cache/img/` contains only namespace directories, never a loose `<sha>.<ext>`

### Requirement: CBZ export route
`GET /export/cbz?plugin=<id>&slug=<slug>` SHALL stream a CBZ (zip) of the cached chapter
page images for that manga, entries named `chNNN/pNNN.<ext>` after the zero-padded file
paths. Archive order SHALL be reading order: entries SHALL be ordered by chapter number and
then by page number, compared **numerically**. The implementation SHALL NOT rely on
lexicographic ordering of the entry names, because chapter directories are padded to a
minimum of three digits and a four-digit chapter name (`ch1000`) sorts before `ch999`.
An optional `/<chNNN>` suffix on the slug SHALL narrow the export to directories whose name
starts with that prefix. Empty cache for a requested slug SHALL produce an empty archive,
not an error.

#### Scenario: Downloadable CBZ
- **WHEN** a slug whose pages were cached is exported
- **THEN** the response is a valid zip whose entries are the cached page images, openable by
  any reader

#### Scenario: Unknown slug still 200
- **WHEN** `GET /export/cbz` targets a slug with no cached pages
- **THEN** the response is an empty-but-valid zip, not a 404

#### Scenario: Chapter count crosses the padding width
- **WHEN** a slug has cached pages under `ch999` and `ch1000` and is exported
- **THEN** the entry for chapter 999 precedes the entry for chapter 1000 in the archive,
  matching reading order despite `ch1000` sorting first lexicographically

#### Scenario: Chapter filter suffix
- **WHEN** the slug carries a `/ch003` suffix
- **THEN** only chapter directories whose name starts with `ch003` are exported

### Requirement: Slug uniqueness without a DB
A slug SHALL be derived from the manga title; the host SHALL disambiguate colliding slugs by
suffixing the last 8 characters of the manga id (no schema change). Slugs SHALL be
filesystem-safe lowercase, at most 64 characters.

#### Scenario: Two manga with the same title
- **WHEN** two different manga resolve to the slug `solo-leveling`
- **THEN** page stores land under distinct directories distinguished by the manga-id suffix

### Requirement: Namespace cutover on first boot after upgrade
On the first boot where a namespace resolver is configured, the host SHALL move
`data/cache/img/` aside and recreate it empty, because its directories were keyed by plugin id
and are stale by definition. The moved tree SHALL be removed by the `.legacy-` sweep on a
following boot, and a stamp file SHALL keep the cutover to a single boot.

#### Scenario: First boot after the change
- **WHEN** the host boots with a resolver configured and `data/cache/img/<id>/` directories on
  disk
- **THEN** those directories are gone from `img/`, the tree is empty, and the cache refills on
  demand

#### Scenario: Cutover happens once
- **WHEN** the host boots again after the cutover
- **THEN** the refilled `img/` tree is untouched and only the `.legacy-img` copy is swept

### Requirement: No migration of id-keyed cache directories
No id-keyed directory SHALL be migrated into a namespace directory: the cached files are
content-addressed by URL and are re-fetched on demand. The cutover SHALL NOT run when no
namespace resolver is configured, because then the plugin id *is* the namespace and the
existing tree is live.

#### Scenario: No resolver configured
- **WHEN** a cache is constructed without a namespace resolver over an existing `img/<id>/` tree
- **THEN** the tree is left intact and indexed as before


### Requirement: REQ-cache-layout-14

The remote page-image fetch gate is a per-(host, plugin) counting semaphore sized by the plugin manifest `image_concurrency` (default 1, clamped 1..8); covers and cache hits bypass the gate.

#### Scenario: per-plugin limit gates concurrent fetches

- **WHEN** more than image_concurrency page-image misses for the same host are in flight for one plugin
- **THEN** at most image_concurrency fetch_() calls for that host run at once; excess callers wait until a permit frees

#### Scenario: default stays serial

- **WHEN** manifest omits image_concurrency
- **THEN** at most one in-flight fetch per host per plugin — identical to the REQ-cache-layout-13 behavior

#### Scenario: clamped to a sane range

- **WHEN** manifest sets image_concurrency outside 1..8
- **THEN** the limit is clamped to 1..8

#### Scenario: per-plugin independence

- **WHEN** two plugins fetch from the same URL host
- **THEN** each plugin gates its own fetches with its own limit under that shared host

### Requirement: REQ-cache-layout-13

Cache::img_ensure serializes remote page-image fetches per URL host: concurrent misses on one host take a per-host gate so at most one upstream fetch per host is in flight at a time; cache hits and distinct hosts are unaffected.

#### Scenario: misses to one host serialize

- **WHEN** two img_ensure misses for URLs on the same host run concurrently
- **THEN** the second img_ensure call returns only after the first fetch_() completes; their fetch_() sections do not overlap

#### Scenario: distinct hosts stay parallel

- **WHEN** two img_ensure misses target different URL hosts
- **THEN** both fetch_() calls may run concurrently (no shared gate)

#### Scenario: hits never gate

- **WHEN** img_ensure is called for a URL already cached
- **THEN** img_ensure returns without touching the gate

#### Scenario: gate is invisible to results

- **WHEN** a serialized fetch fails (403)
- **THEN** each returns the stored path it would have produced ungated; failure of one does not fail the other