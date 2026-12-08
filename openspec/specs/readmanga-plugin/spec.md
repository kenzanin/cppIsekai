# readmanga-plugin Specification

## Requirements


### Requirement: REQ-READMANGA-1

The plugin SHALL support `search` via `GET /browse?title=<q>&page=N` when a query is present, and via `GET /browse/genre/<lowercased tag>&page=N` when only tags are given, returning ok-shaped `{items,total,pages}` with the manga slug as `id`, the unescaped anchor title as `name`, and the absolute CDN cover.

#### Scenario: title search

- **WHEN** the plugin is called with method search and title=dungeon
- **THEN** the response is ok-shaped with 10 items, each carrying slug id, unescaped title and absolute bcdn cover, and total=52

#### Scenario: genre archive

- **WHEN** the plugin is called with method search, an empty title and tags=Slice Of Life
- **THEN** the archive page is fetched and 10 cards are returned with pages=110

#### Scenario: paging

- **WHEN** page=2 is passed
- **THEN** the URL carries page=2 and the next page's cards are returned

#### Scenario: query beats genre

- **WHEN** both a query and tags are passed
- **THEN** the query is used, because the site ignores ?title= on genre archives

#### Scenario: no matches

- **WHEN** the query matches nothing
- **THEN** the response is {ok:true,data:{items:[],total:0,pages:1}}

### Requirement: REQ-READMANGA-2

The plugin SHALL support `detail` for params `id` (slug), returning name from the page h1, absolute cover from the cover img, normalized status from the Status row, genre anchors as tags, authors from the Author row (skipping `N/A`), and the site-authored description from the meta description with an HTML-stripped summary-tab fallback.

#### Scenario: full detail

- **WHEN** detail is called for jui-san-no-oshigoto-in-isekai
- **THEN** name, cover, status Ongoing, six genre tags, author Aozora Choco and the meta description are returned

#### Scenario: unknown author

- **WHEN** the Author row reads N/A
- **THEN** authors is an empty list

#### Scenario: empty id

- **WHEN** id is an empty string
- **THEN** the response is {ok:false,error} and no fetch is made

### Requirement: REQ-READMANGA-3

The plugin SHALL support `chapters` by parsing the detail page's `a[data-chapter]` anchors (the site has no AJAX chapter endpoint), returning one item per anchor with a composite `slug:token` id, numeric `number` (fractional tokens such as 27.5 preserved), label `title`, `release_at` as unix seconds parsed from the relative date that follows the anchor (`0` when absent), sorted ascending by number.

#### Scenario: chapter list

- **WHEN** chapters is called for jui-san-no-oshigoto-in-isekai
- **THEN** 81 items are returned with composite ids, ascending numbers and unix-second release_at

#### Scenario: fractional chapter

- **WHEN** the title carries a 27.5 token
- **THEN** the item's id keeps the token verbatim and its number is 27.5

#### Scenario: empty slug

- **WHEN** id is an empty string
- **THEN** the response is {ok:true,data:[]} and no fetch is made

### Requirement: REQ-READMANGA-4

The plugin SHALL support `pages` keyed by the composite `slug:token`, fetching `/read/<slug>/chapter-<token>` and returning the absolute URLs of the page images (matched on their `... page N` alt text) in document order.

#### Scenario: page list

- **WHEN** pages is called with jui-san-no-oshigoto-in-isekai:1
- **THEN** 24 absolute bcdn jpg URLs are returned in document order

#### Scenario: fractional chapter pages

- **WHEN** pages is called with a 27.5 token
- **THEN** the /chapter-27.5 path answers and its 3 pages are returned

#### Scenario: missing colon

- **WHEN** the id is not a composite slug:token
- **THEN** the plugin returns {ok:false,error} naming the composite id contract

#### Scenario: chapter without pages

- **WHEN** the chapter page renders no page images
- **THEN** the plugin returns {ok:false,error} naming the chapter instead of an empty list

### Requirement: REQ-READMANGA-5

The plugin SHALL support `genres` by parsing the schema.org ItemList embedded in `/browse/genre`, returning the genre names in document order, deduplicated.

#### Scenario: archive index

- **WHEN** genres is called
- **THEN** 93 names are returned starting with 4 Koma, Action, Adaptation

#### Scenario: tag resolves to archive

- **WHEN** a returned genre name is lowercased and percent-encoded as a search tag
- **THEN** the archive answers 200 with manga cards rather than a 404 page