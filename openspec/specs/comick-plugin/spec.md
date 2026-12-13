# comick-plugin Specification

## Requirements


### Requirement: REQ-COMICK-1

search hits GET /api/search?type=comic&q=<q> (+cursor). The site ignores limit/page and answers 50 rows with next_cursor, so the plugin walks cursors until the requested (page-1)*limit+limit window is covered and slices it locally. items carry slug as id, title, default_thumbnail as cover, the mapped status and the /comic/<slug> url; total is the window end and pages is page+1 while more remain.

#### Scenario: keyword window

- **WHEN** search title=solo leveling page=1 limit=12
- **THEN** 12 items, first is Solo Leveling, pages reports a next page

#### Scenario: empty query browses

- **WHEN** search with empty q
- **THEN** the newest titles come back, no error

### Requirement: REQ-COMICK-2

detail reads /comic/<slug> and parses the embedded comic-data JSON blob: title, desc (HTML stripped), default_thumbnail, the int status mapped to the host vocabulary, md_comic_md_genres names as tags, authors and artists names.

#### Scenario: detail from the blob

- **WHEN** detail id=00-live-dungeon
- **THEN** name Live Dungeon!, 6 tags, 2 authors, status Ongoing, CDN cover

#### Scenario: unknown slug

- **WHEN** detail id=nope
- **THEN** ok false with the upstream reason

### Requirement: REQ-COMICK-3

chapters pages /api/comics/<slug>/chapter-list?lang=en&chapOrder=asc until pagination.last_page and collapses the one-row-per-group uploads to one entry per chapter number (first row wins). Chapter id is the full release key <slug>/<hid>-chapter-<chap>-<lang> that the pages route feeds back verbatim; empty upstream titles fall back to "Chapter <n>".

#### Scenario: group uploads collapse

- **WHEN** chapters of 00-solo-leveling (1774 en rows)
- **THEN** 209 entries, one per chapter number, ascending

#### Scenario: decimal chapters kept

- **WHEN** a chapter numbered 0.1
- **THEN** number 0.1 and the id carries -chapter-0.1-en

### Requirement: REQ-COMICK-4

pages GET /api/comics/<chapter-id> returns chapter.images[].url in list order as absolute https URLs on the comicknew CDN; the manifest pins image_referer so /cache/img can fetch them.

#### Scenario: page list

- **WHEN** pages id=00-live-dungeon/GAJxPZB-chapter-88-en
- **THEN** 38 absolute CDN urls in reading order

#### Scenario: image fetch

- **WHEN** GET /cache/img for the first page
- **THEN** 200 image bytes