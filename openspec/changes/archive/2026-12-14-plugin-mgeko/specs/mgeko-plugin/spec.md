## ADDED Requirements

### Requirement: REQ-MGEKO-1

The manifest declares runtime lua, capabilities search, detail, chapters, pages and genres, a square logo and paginates=true.

#### Scenario: manifest loads

- **WHEN** the daemon reloads plugins with mgeko linked into data/plugins
- **THEN** GET /api/plugins lists mgeko enabled and /plugin/mgeko/logo serves a PNG

## MODIFIED Requirements

### Requirement: REQ-MGEKO-2

Search queries /browse-comics/data/ with q, include_genres, page and safe_mode=0, maps the 24 comic cards of results_html to items with slug id and absolute cover, and reports total_results and num_pages.

#### Scenario: title search

- **WHEN** search is called with title=dungeon page=1
- **THEN** ok=true, 24 items, total 188, pages 8

#### Scenario: genre filter

- **WHEN** search is called with tags=Isekai
- **THEN** items are genre-filtered and pages reflects the site page count

### Requirement: REQ-MGEKO-3

Detail reads /manga/<slug>/ for title, og:image cover, status, author, genre chips and the summary after the site boilerplate marker.

#### Scenario: detail metadata

- **WHEN** detail is called with a slug
- **THEN** status is a host canonical value, tags are plain strings and description carries no markup

### Requirement: REQ-MGEKO-4

Chapters returns every row from /manga/<slug>/all-chapters/ when the detail page offers it, ascending by number, with the printed label and the row time datetime as release_at.

#### Scenario: chapter list

- **WHEN** chapters is called for time-stop-brave
- **THEN** 78 rows ascend 1..73 including 3.5 and 10.1, each carrying an epoch release_at

### Requirement: REQ-MGEKO-5

Pages fetches the reader href and returns every img.mgr-page src in document order, excluding the credits strip.

#### Scenario: reader pages

- **WHEN** pages is called with a chapter href
- **THEN** ok=true with the full ordered image list and no credits image

### Requirement: REQ-MGEKO-6

Genres returns the sorted chips from the browse page include_genres panel; test_plugin covers the pure parse helpers without network.

#### Scenario: genre chips and helpers

- **WHEN** genres is called or the fixture plugin is exercised
- **THEN** chips are sorted strings and helper assertions pass

