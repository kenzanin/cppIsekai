# mangaball-plugin Specification

## Requirements


### Requirement: REQ-MBALL-1

search takes a keyword and/or a genre list and returns a page slice of title/search-advanced. Keyword rides `keyword`; genres ride `included_tags` as comma-separated tag ids resolved from the genre group of /tag/get-grouped. items carry id, name, cover, status; total and pages come from the API pagination.

#### Scenario: keyword window

- **WHEN** search title=isekai page=1 limit=12
- **THEN** 12 items, total 1397, pages 117

#### Scenario: genre-only window

- **WHEN** search tags=Isekai page=1 limit=12
- **THEN** 12 items filtered by the Isekai tag id, total 4018

#### Scenario: keyword plus genre

- **WHEN** search title=dungeon tags=Fantasy
- **THEN** 12 items, total 266 (the API intersects both)

### Requirement: REQ-MBALL-2

detail accepts the 24-hex id, the slug, or the canonical hex-slug form and returns name, cover, status, tags, authors, description, release_at and url. Tags come from the title tag list; credits are deduped because author and authors are the same upstream list.

#### Scenario: detail by hex id

- **WHEN** detail id=68515639702284f83417868d
- **THEN** name, cover on the CDN host, status Ongoing, tags Adventure and Fantasy, 3 deduped authors, synopsis stripped of HTML

#### Scenario: unknown id

- **WHEN** detail id=nope
- **THEN** ok false with the upstream reason

### Requirement: REQ-MBALL-3

chapters walks title/chapter-listing with groupBy=chapter_number at 200 rows per page until the reported total_pages, keeps the first release per chapter number, and returns the list ascending. It stops after a hard page cap so a misreported pagination cannot loop.

#### Scenario: small title

- **WHEN** chapters id=68515639702284f83417868d
- **THEN** 36 chapters ascending 0..22 including fractional numbers

#### Scenario: large title

- **WHEN** chapters id=68515540702284f8341784c8 (One Piece)
- **THEN** 1261 chapters ascending 1..1201, no duplicates

### Requirement: REQ-MBALL-4

pages takes a chapter (release) id and returns every page URL from one /chapter-detail call, in payload order.

#### Scenario: chapter pages

- **WHEN** pages id=6a56d28f6f7f28b86416c605
- **THEN** 344 URLs on the storage CDN hosts

### Requirement: REQ-MBALL-5

genres returns the sorted names of the site genre group from /tag/get-grouped, memoised per runtime.

#### Scenario: genre vocabulary

- **WHEN** genres
- **THEN** 40 names, alphabetically sorted

### Requirement: REQ-MBALL-6

Cover resolution folds backslash separators to slashes, joins relative paths onto the covers CDN host, passes absolute paths through, and falls back to cdn_mangadex when no cover object exists.

#### Scenario: backslash path

- **WHEN** cover path uses a backslash separator
- **THEN** the same file resolves to the covers CDN host with slashes

#### Scenario: no cover object

- **WHEN** image has only cdn_mangadex
- **THEN** that absolute URL is returned