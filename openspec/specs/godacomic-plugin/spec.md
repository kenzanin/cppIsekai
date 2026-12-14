# godacomic-plugin Specification

## Requirements


### Requirement: REQ-GODACOMIC-1

The manifest declares runtime lua, capabilities search, detail, chapters, pages and genres, a square logo, paginates=true and an image_referer for the chapt.top CDN.

#### Scenario: manifest loads

- **WHEN** the daemon reloads plugins with godacomic linked into data/plugins
- **THEN** GET /api/plugins lists godacomic active and /plugin/godacomic/logo serves a PNG

### Requirement: REQ-GODACOMIC-2

Search reads /s/<q>?page=N (30 cards) for a title, /manga-tag/<slug>/page/N (18 cards) for a tag and /allmanga/page/N when both are empty, mapping the card grid to slug ids with absolute covers and reporting the heading count and the pager's last page.

#### Scenario: title search

- **WHEN** search is called with title=dungeon page=1
- **THEN** ok=true, 30 items, total 131, pages 5

#### Scenario: tag browse

- **WHEN** search is called with tags=Isekai
- **THEN** items are tag-filtered and pages is the pager's last page (61)

### Requirement: REQ-GODACOMIC-3

Detail reads /manga/<slug> for the title (the h1 stops before its nested status chip), cover, status, author, tag chips and the synopsis, and remembers the page's data-mid for chapters.

#### Scenario: detail metadata

- **WHEN** detail is called with 00-isekai-meikyuu-de-harem-wo
- **THEN** name is the bare title, status Ongoing, 10 tags, author Sogano Shachi, description carries no markup

### Requirement: REQ-GODACOMIC-4

Chapters resolves the series mid from the detail page (or storage) and reads the full list from /manga/get?mid=<mid>&mode=all, ascending, with ids '<mid>:<cs>' and release_at 0 because the rows print no year.

#### Scenario: chapter list

- **WHEN** chapters is called for 00-isekai-meikyuu-de-harem-wo
- **THEN** 117 rows ascend 0..100 with ids 94:<cs>

### Requirement: REQ-GODACOMIC-5

Pages splits the '<mid>:<cs>' id and reads /chapter/getcontent?m=<mid>&c=<cs> with a site referer, returning every page data-src in order with the promo banner and noscript twins removed.

#### Scenario: reader pages

- **WHEN** pages is called with 94:51872
- **THEN** ok=true with the 42 ordered chapt.top urls and no /comk/offer/ entry

### Requirement: REQ-GODACOMIC-6

Genres returns the sorted tag names from /allmanga/ and keeps their href slugs for the tag search path; test_plugin covers the pure parse helpers without network.

#### Scenario: tag chips and helpers

- **WHEN** genres is called or the fixture plugin is exercised
- **THEN** chips are sorted names, the slug map holds martial-arts for Martial Arts, and helper assertions pass