# mangadot-plugin Specification

## Requirements


### Requirement: REQ-MANGADOT-1

search: GET /api/search?search=<q>&limit=28 returns {manga_list:[{id,title,photo,genres,status}]}; items carry the numeric id, absolute cover url, normalized status; empty query returns the browse first page.

#### Scenario: search returns items

- **WHEN** search q=dungeon
- **THEN** items have id/name/cover and ok=true

#### Scenario: empty query browses

- **WHEN** search with empty q
- **THEN** the call still returns items (browse list), no error

### Requirement: REQ-MANGADOT-2

detail: GET /api/manga/<id> returns manga{title,description,genres,authors,artists,year,status,photo}; authors/artists arrive as JSON-encoded strings and must be decoded to arrays; tags = genres; status normalized via host.text.normalize_status.

#### Scenario: detail decodes credited names

- **WHEN** detail of a title with authors set
- **THEN** authors is the decoded array

### Requirement: REQ-MANGADOT-3

chapters: GET /api/manga/<id>/chapters/list returns one row per group upload; the plugin dedupes by chapter_number keeping the first row, emits id (numeric chapter id), number, title (chapter_title or Chapter <n>), release_at epoch from date_added, ascending by number.

#### Scenario: duplicate group uploads collapse

- **WHEN** the list has 3 rows with chapter_number 1
- **THEN** exactly one chapter with number 1 is returned

### Requirement: REQ-MANGADOT-4

pages: GET /api/uploads/<chapter_id>/images returns images[{url}]; page urls are absolutized against https://mangadot.net; the numeric id the chapters call emitted is the key.

#### Scenario: pages resolve

- **WHEN** pages id=<chapter id>
- **THEN** ordered absolute /chapters/... urls

### Requirement: REQ-MANGADOT-5

genres: GET /api/search?facets=1&limit=1 returns facets[{key,count}]; the plugin answers the facet key names; search accepts genre params as a comma-joined genres= filter.

#### Scenario: facets become chips

- **WHEN** genres method
- **THEN** list of facet names (Romance, Drama, ...)