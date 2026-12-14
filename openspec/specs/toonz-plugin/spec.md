# toonz-plugin Specification

## Requirements


### Requirement: REQ-TOONZ-1

The plugin manifest declares runtime lua, capabilities search/detail/chapters/pages/genres and a square logo; the plugin is loadable from data/plugins.

#### Scenario: manifest loads

- **WHEN** the daemon reloads plugins with toonz linked into data/plugins
- **THEN** GET /plugin/toonz/search exposes all five capabilities and /plugin/toonz/logo serves the logo

### Requirement: REQ-TOONZ-2

Search maps /api/search?q= results to the host envelope with absolute cover URLs, numeric id as slug, and host page count.

#### Scenario: title search

- **WHEN** search is called with q=isekai
- **THEN** ok=true, items carry title, absolute /uploads/covers/ URLs and a total from the API

### Requirement: REQ-TOONZ-3

Detail maps /api/suggestions?comicId= to title, normalized status, description, genres, cover and year.

#### Scenario: detail metadata

- **WHEN** detail is called with a numeric comic id
- **THEN** status is a host canonical value and genres are plain strings

### Requirement: REQ-TOONZ-4

Chapters reads /api/comics/<id>/chapters, orders by chapterNumber and returns composite comicId:chapterId keys with pageCount and date.

#### Scenario: chapter list

- **WHEN** chapters is called with a comic id
- **THEN** rows descend from the latest chapter and ids round-trip into pages

### Requirement: REQ-TOONZ-5

Pages harvests the Cloudflare-gated chapter DOM in an app-local browser and returns ordered absolute /uploads/chapters/ image URLs.

#### Scenario: reader pages

- **WHEN** pages is called with a composite id from chapters
- **THEN** ok=true with every image URL in DOM order and no challenge HTML

### Requirement: REQ-TOONZ-6

Genres reads /api/genres and returns plain name strings; unit tests cover pure parse helpers without live network.

#### Scenario: genre chips and helpers

- **WHEN** genres is called, or the fixture plugin is exercised by test_plugin
- **THEN** chips are strings and helper assertions pass

### Requirement: REQ-TOONZ-7

pages MUST harvest the full image list from the reader page's RSC payload, not from rendered DOM img elements; relative paths MUST be deduped, sorted by numeric stem where present, and resolved under /uploads/.

#### Scenario: all pages from RSC payload

- **WHEN** a reader HTML payload contains 17 chapter image paths but only 5 rendered img elements
- **THEN** page_paths returns every unique `chapters/...` relative path in numeric order, and pages returns the full `/uploads/...` URL list

#### Scenario: hash-named fallback

- **WHEN** filenames carry no numeric stem
- **THEN** page_paths keeps payload order instead of inventing a numeric sort