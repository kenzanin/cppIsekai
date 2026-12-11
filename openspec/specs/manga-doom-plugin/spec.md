# manga-doom-plugin Specification

## Requirements


### Requirement: REQ-DOOM-1

search takes a keyword or a genre list and returns a host-window slice of the site listing. Keyword queries hit /advanced-search?term=<q>&page=<n> (12 rows per page); a genre-only query hits /category/<slug>/<n> (20 rows per page). Both listings are walked far enough to cover the requested window, deduped by slug across overlapping site pages, then sliced. pages is the host page count derived from the site pager; total is reported only when the walk reached the site's last page.

#### Scenario: keyword window

- **WHEN** search title=isekai page=2 limit=12
- **THEN** 12 items from site page 2 and pages=5

#### Scenario: genre window

- **WHEN** search tags=Isekai page=3 limit=12
- **THEN** 12 items from category page 2 rows 4..15

#### Scenario: past the end

- **WHEN** search page beyond the site's last page
- **THEN** items is empty and total equals the real count

#### Scenario: no term and no genre

- **WHEN** search with neither
- **THEN** ok is false with a manga-doom error

### Requirement: REQ-DOOM-2

detail reads the title page: name from the manga-info heading, cover from the rendered mobile-img (falling back to og:image), status from the Status row normalized through host.text.normalize_status, tags from the Categories row, authors and artists from their rows (anchors, skipping the dash placeholder), and the description from the note block stripped of HTML.

#### Scenario: detail facts

- **WHEN** detail id=moto-sekai-ichii-subchara-ikusei-nikki-hai-player-isekai-wo-kouryakuchuu
- **THEN** name, cover, status, tags, authors, artists and description are populated

#### Scenario: placeholder artist

- **WHEN** the artist row is a single dash
- **THEN** artists is empty instead of carrying the dash

### Requirement: REQ-DOOM-3

chapters parses the chapter-list block of the title page, one row per <slug>/<chapter> link with its title and relative date. The date string carries no ago suffix, so one is appended before host.text.date_epoch. The chapter id keeps the slug prefix because the numeric token is not unique across titles; output sorts ascending by number.

#### Scenario: ascending order

- **WHEN** the page lists chapters newest first
- **THEN** the plugin output is sorted by number ascending

#### Scenario: relative date

- **WHEN** the row date reads 1 Year
- **THEN** release_at is a real epoch, not 0

### Requirement: REQ-DOOM-4

pages takes the <slug>/<chapter> id, fetches /<slug>/<chapter>/all-pages once and returns every chapter image in document order. Images are served from the s16 CDN host, which needs a Referer from the site.

#### Scenario: pages for a chapter

- **WHEN** pages id=one-piece1/1059
- **THEN** 19 ordered CDN image urls

#### Scenario: id without a slug prefix

- **WHEN** pages id is not <slug>/<chapter>
- **THEN** ok is false with a manga-doom error

### Requirement: REQ-DOOM-5

genres derives the vocabulary from /all-genres (35 category rows, slug plus label), memoised for the runtime. Genre names map case-insensitively onto category slugs.

#### Scenario: genre list

- **WHEN** genres is called
- **THEN** the site's 35 labels come back in page order

#### Scenario: unknown genre

- **WHEN** tags carries a name the site does not list
- **THEN** it is dropped instead of failing

### Requirement: REQ-DOOM-6

Covers are rewritten to the host that actually serves them: /pictures/<id>/<file> becomes the s16 CDN url when the file name starts with a digit or the id is below 1200, and stays on the origin otherwise. Both families are served through the host image cache with the site's Referer.

#### Scenario: numeric file name

- **WHEN** the cover is /pictures/724/1567677244.jpg
- **THEN** the url is rewritten to the s16 CDN

#### Scenario: old record

- **WHEN** the cover is /pictures/100/kinnikuman.jpg
- **THEN** the url is rewritten to the s16 CDN

#### Scenario: recent descriptive name

- **WHEN** the cover is /pictures/1894/love-love-love.jpg
- **THEN** the origin url is kept