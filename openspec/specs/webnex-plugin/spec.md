# webnex-plugin Specification

## Requirements


### Requirement: REQ-WEBNEX-1

search: GET /browse?q=<q>&page=<n> renders one card-item per series; the plugin emits the /manga/ slug as id, the card title as name, the absolute cover url, and the results-count total. An empty query lists the browse first page.

#### Scenario: search returns cards

- **WHEN** search q=dungeon
- **THEN** items carry slug, name and cover and ok is true

#### Scenario: empty query browses

- **WHEN** search with empty q
- **THEN** the first browse page is returned without error

### Requirement: REQ-WEBNEX-2

detail: the manga page supplies name, cover, description and genre tags; status and release year come from the series-badges row, where normalize_status passes unknown words through, so only canonical statuses count and the year comes from the from=YYYY badge link.

#### Scenario: status badge wins over kind badges

- **WHEN** the badge row lists Manga and Completed
- **THEN** status is Completed

#### Scenario: year becomes release_at

- **WHEN** the badge row links from=2023
- **THEN** release_at is the 2023-01-01 epoch

### Requirement: REQ-WEBNEX-3

chapters: the manga page lists one ch-row per uploading group, 50 per page, paged by page=N#chapters up to the last pager link and capped at MAXPAGES. Rows dedupe by chapter number keeping the first row; the id is the read path without its group query; output is ascending by number.

#### Scenario: group duplicates collapse

- **WHEN** chapter 47 is uploaded by two groups
- **THEN** one chapter 47 remains and the second upload id is absent

#### Scenario: pager pages are walked

- **WHEN** the pager links page 14
- **THEN** pages 2 to 14 are fetched and merged before dedupe

### Requirement: REQ-WEBNEX-4

pages: the reader pages endpoint answers only a browser session standing on that chapter and refuses plain fetches even with cookies, so the plugin navigates the daemon browser to the reader page, evaluates an in-page fetch of the JSON, and absolutizes the api image entries against the site. Chapter ids outside the word/dash/underscore set are rejected before they reach the browser script.

#### Scenario: in-page fetch returns the page list

- **WHEN** pages is called with a valid chapter id
- **THEN** ok is true and absolute image urls are returned

#### Scenario: bad chapter id is rejected

- **WHEN** the id contains a quote or a slash
- **THEN** ok is false and the browser is not touched