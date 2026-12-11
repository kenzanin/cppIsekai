# topmanga-plugin Specification

## Requirements


### Requirement: REQ-TOPMANGA-1

search: GET /api/app/v1/search?q=<query>&page=<n> for a query, GET /api/app/v1/list?sort=popular&page=<n>[&genre=<slug>] for an empty query (tags[0] as the genre). Every request carries X-App-Install with the persisted install id. Items map slug->id, title->name, cover, status, url. data.pages = page + (hasNext and 1 or 0).

#### Scenario: query search

- **WHEN** search with title=solo
- **THEN** items carry slug ids, names, cover urls and canonical status; no error

#### Scenario: empty query browses

- **WHEN** search with no query and tags={action}
- **THEN** the upstream request carries genre=action and rows come back

#### Scenario: hasNext drives paging

- **WHEN** the response has hasNext=true on page 1
- **THEN** data.pages is 2

### Requirement: REQ-TOPMANGA-2

detail: GET /api/app/v1/series/<slug> returns title, cover, status, altTitles, description, type, genres, authors, releaseYear, chapters, similar. The plugin answers name, alt_name (altTitles[0]), description (HTML-stripped), cover, status, tags (genres, dashes->spaces), authors, release_at (Jan 1 of releaseYear UTC, 0 when absent) and url.

#### Scenario: facts mapped

- **WHEN** detail of solo-leveling
- **THEN** name, description, tags, authors and release_at are populated

#### Scenario: no release year

- **WHEN** a series without releaseYear
- **THEN** release_at is 0

### Requirement: REQ-TOPMANGA-3

chapters: series.chapters rows carry a string number (e.g. "200.5"), name, publishedAt (epoch ms) and url. The plugin keeps the first row per parsed number, sorts ascending, and emits composite ids slug:number (the pages endpoint needs both halves).

#### Scenario: decimal numbers

- **WHEN** the series lists chapter 200.5
- **THEN** a row with number 200.5 and id slug:200.5 is emitted

#### Scenario: duplicate numbers collapse

- **WHEN** two rows share a number
- **THEN** only the first is kept

### Requirement: REQ-TOPMANGA-4

pages: GET /api/app/v1/series/<slug>/<number> with X-App-Install returns {pages:[url,...],referer}. The plugin splits the composite chapter id, requests both halves, and returns the page urls. A composite id without a colon fails with a clear error; the header is what lifts the 3-page cap.

#### Scenario: full page list

- **WHEN** pages for solo-leveling:1
- **THEN** the page count matches the site's full list (27), not the 3-page cap

#### Scenario: malformed id

- **WHEN** pages with a bare slug
- **THEN** ok=false with a slug:number error

### Requirement: REQ-TOPMANGA-5

genres: GET /api/app/v1/genres is a bare [{slug,count}] array; the plugin returns the slug strings so the search chip row round-trips the value the list endpoint accepts.

#### Scenario: slug chips

- **WHEN** genres is called
- **THEN** a list of slug strings is returned