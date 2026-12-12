# image-cache Specification

## Purpose

Defines the host-side disk cache, offline fallback, and reader prefetch behavior that keep an already-opened manga fully usable while the network is unreachable.

## Requirements

### Requirement: Disk cache with LRU cap
The host SHALL cache image bodies under `data/cache/img/` and plugin JSON responses under
`data/cache/api/`, one shared LRU pool capped by `cache_max_mb` (ini, default 2048); on
overflow the least-recently-used files are evicted. Cache presence and recency survive
restart (index rebuilt from disk).

#### Scenario: Insert evicts oldest
- **WHEN** the pool is at `cache_max_mb` and a new image is stored
- **THEN** the least-recently-used cached file is deleted and the new file is present

#### Scenario: Restart keeps cache
- **WHEN** the host restarts with populated `data/cache/`
- **THEN** previously cached images still serve and count toward the cap

### Requirement: Serve-through image route
`GET /cache/img?url=` SHALL return the cached file with its content type; on miss online it
fetches, stores, then serves; on miss offline it returns 404.

#### Scenario: Second view is local
- **WHEN** the same image URL is requested twice with the network up
- **THEN** the first request populates the cache and the second is served from disk

### Requirement: Offline via proxy option
The ini `proxy` value SHALL be used as proxy for every outbound request (plugin
`http.fetch` and image fetch); an unreachable proxy makes all live calls fail while cached
data remains served.

#### Scenario: Cached manga opens offline
- **WHEN** `proxy` points at an unreachable host and a manga whose pages/chapters were
  previously viewed is opened
- **THEN** detail, chapter list, and cached page images all render from cache, each
  response marked `cached:true` where served from the stale layer

#### Scenario: Uncached offline miss
- **WHEN** offline and a never-viewed page is requested
- **THEN** the image route answers 404 and the API route answers its failure shape

### Requirement: Stale-serve on failure
For opted-in read routes the host SHALL persist every successful plugin response keyed by
plugin+method+sorted query, and on any later failure (`ok:false` or transport) SHALL return
the last-good entry with `cached:true` when one exists.

#### Scenario: Upstream down, cache answers
- **WHEN** the plugin call fails and a previous identical query succeeded
- **THEN** the route returns the previous payload with `cached:true`

### Requirement: Sliding prefetch window
`POST /reader/position` `{"chapter": <id>, "page": <n>}` SHALL (re)compute the next 10
unread pages: chapters in ascending order, skipped chapters excluded, starting after the
current page, crossing chapter boundaries; the worker caches exactly the not-yet-cached
ones. `POST /chapter/<id>/skip` `{"skipped": bool}` SHALL persist the flag and re-run the
window.

#### Scenario: Boundary spill
- **WHEN** position is the last page of ch1 and ch2 is not skipped
- **THEN** the remaining window pages come from the start of ch2

#### Scenario: Skip reroutes the window
- **WHEN** the same position holds and ch2 is then marked skipped
- **THEN** the window pages now come from ch3 and no ch2 pages are fetched

#### Scenario: Already-cached pages are not refetched
- **WHEN** the window is recomputed after page turn
- **THEN** only pages absent on disk are downloaded


### Requirement: REQ-IMG-9

The image fetcher MUST treat a 2xx with a non-image content-type as a failed image fetch and retry once without browser emulation, referer or spoofed UA.

#### Scenario: Browser-fingerprinted request hits an edge challenge

- **WHEN** an image URL answers 2xx with a non-image content-type
- **THEN** the fetch retries once plain with an honest UA and serves the image bytes

#### Scenario: Interstitial never reaches the cache

- **WHEN** the first attempt returns 200 text/html
- **THEN** the challenge body is not stored and the retry answer is served instead

#### Scenario: Packed-chapter range page

- **WHEN** the image URL carries #bytes=a-b
- **THEN** the retry keeps the Range header so only that page's bytes are fetched

### Requirement: REQ-IMG-10

The host SHALL expose an image cache clear action scoped to a single (plugin, slug) and an all-images clear action; UI actions SHALL report the result and refresh the affected view.

#### Scenario: per-title clear

- **WHEN** a user presses Clear image cache on a manga detail page
- **THEN** POST /api/cache/clear-images {plugin,slug} removes that title's cached pages and reports the removed count

#### Scenario: clear all from settings

- **WHEN** a user presses Clear image cache (all) in Settings
- **THEN** all img/ entries are removed while api envelopes remain

#### Scenario: gui parity

- **WHEN** a DGUI user presses Clear img cache on detail
- **THEN** the route is called and detail reloads so cached counts update

### Requirement: REQ-image-cache-7

When a page image fetch fails and the request carries a page context, the host SHALL schedule one background page-list re-parse for that release, replacing its stored page-url rows on success. The trigger SHALL be rate-limited per plugin+slug by an in-process time gate so one failed chapter costs a single refresh, and SHALL NOT fire on cache hits, for disabled plugins, or without a complete page context.

#### Scenario: failed page fetch refreshes the page list

- **WHEN** a /cache/img page request with full page context misses cache and the upstream fetch fails
- **THEN** the host schedules one background re-parse of that release and replaces its stored page-url rows when the parse returns urls

#### Scenario: guard limits refresh storms

- **WHEN** several pages of one plugin+slug fail inside the guard window
- **THEN** the first failure schedules the refresh and later failures inside the window do not

#### Scenario: cached hit never triggers a refresh

- **WHEN** the image is served from disk
- **THEN** no refresh is scheduled

#### Scenario: incomplete context does not trigger

- **WHEN** the request lacks plugin/slug/ch/page context or the plugin is disabled
- **THEN** no refresh is scheduled

### Requirement: REQ-image-cache-8

The web reader SHALL retry a failed page image once, with a cache-buster appended, after a short delay, and only when the failed load carried a page context (it came from /api/pages).

#### Scenario: failed image retries once against a refreshed list

- **WHEN** an <img> in the web reader errors and the request had a page context
- **THEN** the image element retries once into /cache/img and renders when the refreshed url serves

#### Scenario: retry happens once per image load

- **WHEN** the retried image errors again
- **THEN** no further retry happens for that image element

#### Scenario: gallery-style loads are untouched

- **WHEN** an image without page context errors
- **THEN** no retry occurs (gallery keeps its hide-on-error behavior)