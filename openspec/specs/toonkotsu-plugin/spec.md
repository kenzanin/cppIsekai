# toonkotsu-plugin Specification

## Requirements


### Requirement: REQ-TOONKOTSU-1

search: GET /api/browse?q=<query>&tags=<comma names>&page=<n> returns {items,total,page,pages}; items carry id, title, cover filename, status. The plugin maps the host (page,limit) window onto the site's fixed 36-row blocks and slices it, and passes total through so the host derives the page count.

#### Scenario: window slices a site block

- **WHEN** host page 3 limit 12 (start=24)
- **THEN** rows 24..35 of the fetched 36-row block are returned

#### Scenario: empty query browses

- **WHEN** search with no query
- **THEN** the call returns the site's default browse listing, no error

#### Scenario: tags filter rides the request

- **WHEN** search with tags=Action,Fantasy
- **THEN** the upstream request carries tags=Action,Fantasy

### Requirement: REQ-TOONKOTSU-2

detail: GET /api/titles?ids=<id> returns items[{title,altTitle,cover,status,year,authors,artists,tagNames,addedAt}]; the description and startDate come from the manga page JSON-LD ComicSeries blob. The plugin answers name, alt_name, description, cover, status, tags, authors, artists, release_at and url.

#### Scenario: description from JSON-LD

- **WHEN** detail of a title
- **THEN** description is the ComicSeries description, not empty

#### Scenario: unknown id fails

- **WHEN** detail of an id the API does not know
- **THEN** ok=false with an error

### Requirement: REQ-TOONKOTSU-3

chapters: GET /api/chapters/<id> returns chapters rows with id, number, title, pages, date, groups and alt. The plugin dedupes by chapter number preferring the non-alt release, emits the full chapter id, number, title (or Chapter <n>), release_at epoch and pages, ascending by number.

#### Scenario: alt releases collapse

- **WHEN** three rows share number 0 and two are alt
- **THEN** one chapter with number 0, the non-alt id

#### Scenario: ascending order

- **WHEN** the API list is unordered
- **THEN** chapters ascend by number

### Requirement: REQ-TOONKOTSU-4

pages: the reader page /read/<chapterId> carries the chapter's page count; the plugin emits that many page URLs img.toonkotsu.com/api/page/<chapterId>/data/<i> for i from 0, in reading order.

#### Scenario: page urls are derived

- **WHEN** pages of a chapter with 3 pages
- **THEN** three urls ending /data/0, /data/1, /data/2

#### Scenario: missing page count fails

- **WHEN** the reader page carries no chapter block
- **THEN** ok=false with an error

### Requirement: REQ-TOONKOTSU-5

genres: GET /api/tags returns tags with id, name and group, groups being genre, theme, content and format; the plugin answers only the genre-group names, the vocabulary the browse tags= filter accepts.

#### Scenario: genre chips

- **WHEN** genres method
- **THEN** names of group=genre tags only