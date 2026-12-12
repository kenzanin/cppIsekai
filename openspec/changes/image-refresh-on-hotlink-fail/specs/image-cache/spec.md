## ADDED Requirements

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

