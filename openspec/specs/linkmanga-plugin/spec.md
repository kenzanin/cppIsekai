# linkmanga-plugin Specification

## Requirements


### Requirement: REQ-LINKMANGA-1

The manifest declares runtime lua, capabilities search, detail, chapters, pages and genres, a logo, paginates=true and the site's own image_referer.

#### Scenario: manifest loads

- **WHEN** the daemon reloads plugins with linkmanga linked into data/plugins
- **THEN** GET /api/plugins lists linkmanga active and /plugin/linkmanga/logo serves a PNG

### Requirement: REQ-LINKMANGA-2

Search reads the Cloudflare-gated SERP /?s=<q>&post_type=wp-manga (page 2+ as /page/<n>/?s=...) for cards, the heading count and the pager, falling back to the open autocomplete feed (admin-ajax, action=wp-manga-search-manga) when the SERP yields nothing.

#### Scenario: title search

- **WHEN** search is called with title=isekai page=1
- **THEN** ok=true, 10 cards, total 10, pages 2

#### Scenario: feed fallback

- **WHEN** the SERP cannot be fetched
- **THEN** items come from the autocomplete feed with slug ids and empty covers, pages 1

### Requirement: REQ-LINKMANGA-3

Detail reads /manga/<slug>/ for the h1 title, summary_image cover, status row, author, genre links and the synopsis.

#### Scenario: detail metadata

- **WHEN** detail is called for isekai-demo-bunan-ni-ikitai-shoukougun-2
- **THEN** status Ongoing, 5 genres, author Antai, description carries no markup

### Requirement: REQ-LINKMANGA-4

Chapters parses the detail page's own wp-manga-chapter rows ascending, taking the number from the printed label and the date from the row's <i> as an epoch.

#### Scenario: chapter list

- **WHEN** chapters is called for isekai-demo-bunan-ni-ikitai-shoukougun-2
- **THEN** 54 rows ascend 1..40.2 with 2026-12-10 epochs

### Requirement: REQ-LINKMANGA-5

Pages reads the reader href and returns every img.wp-manga-chapter-img src in document order with surrounding whitespace trimmed and duplicates collapsed.

#### Scenario: reader pages

- **WHEN** pages is called with a chapter href
- **THEN** ok=true with the ordered linkmanga.com upload urls and no site chrome

### Requirement: REQ-LINKMANGA-6

Genres returns the sorted advanced-search genre labels, parsed from checkbox markup in both the served and browser-serialized shapes; test_plugin covers the pure parse helpers without network.

#### Scenario: genre list and helpers

- **WHEN** genres is called or the fixture plugin is exercised
- **THEN** 36 sorted labels are returned and helper assertions pass