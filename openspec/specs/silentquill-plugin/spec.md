# silentquill-plugin Specification

## Requirements


### Requirement: REQ-SQ-1

The plugin SHALL support `search` via the server-rendered `GET /search/?q=<q>&genre=<slug>&page=N` page, returning ok-shaped `{items,total,pages}` with the series slug as `id`, the card title as `name` and the absolute `/img/` proxy cover. Genre names SHALL be resolved to slugs against the site's own filter options, and `pages` SHALL be computed as ceil(total/24).

#### Scenario: query search

- **WHEN** search is called with title=incubus
- **THEN** the response is ok-shaped with 2 items, each carrying the slug id, unescaped title and absolute /img cover

#### Scenario: query plus genre

- **WHEN** search is called with title=incubus and tags=Fantasy
- **THEN** both filters reach the URL as ?q=&genre= and only matching items are returned

#### Scenario: genre only

- **WHEN** search is called with tags=Fantasy and page=2
- **THEN** 24 cards are returned for page 1 and pages reflects ceil(total/24)

#### Scenario: label to slug

- **WHEN** search is called with tags=Girls' Love
- **THEN** the slug girls-love is used and the archive returns its single title

#### Scenario: no matches

- **WHEN** the query matches nothing
- **THEN** the response is ok-shaped with an empty items list and total 0

### Requirement: REQ-SQ-2

The plugin SHALL support `detail` for params `id` (slug), returning the h1 title, the cover pinned by the `view full size` aria-label anchor, the normalized Status row, `/search/?genre=` links as tags and the meta description.

#### Scenario: full detail

- **WHEN** detail is called for the-patchwork-hero
- **THEN** name, cover, normalized status, genre tags and the meta description are returned

#### Scenario: cover picks the series art

- **WHEN** the page carries volume thumbnails alongside the series cover
- **THEN** the aria-label anchor yields the series cover, not a volume thumbnail

#### Scenario: empty id

- **WHEN** id is an empty string
- **THEN** the response is ok-shaped false with an error naming the missing id

### Requirement: REQ-SQ-3

The plugin SHALL support `chapters` from the detail page rows, returning one item per own-title row with a composite `slug:token` id, numeric `number` (fractions preserved), label `title` and `release_at` as unix seconds from the row's relative age, sorted ascending.

#### Scenario: own rows only

- **WHEN** chapters is called for incubus-banishment
- **THEN** 6 rows are returned with composite slug:token ids and ascending numbers

#### Scenario: foreign rows filtered

- **WHEN** the detail page also lists Latest rows for other series
- **THEN** rows whose token does not start with the slug are skipped, so only the title's own chapters are returned

#### Scenario: fractional numbers

- **WHEN** rows carry labels like Ch. <!-- -->3.3
- **THEN** numbers 2.1 and 3.3 are returned as floats

#### Scenario: relative dates

- **WHEN** the row's age label is a bare relative phrase such as 3 months
- **THEN** release_at carries unix seconds rather than 0

### Requirement: REQ-SQ-4

The plugin SHALL support `pages` keyed by the composite `slug:token`, returning the absolute URLs of every `/img/p/` path found in the chapter page's RSC payload, in document order.

#### Scenario: payload page list

- **WHEN** pages is called with incubus-banishment:incubus-banishment-chapter-1
- **THEN** 54 absolute /img/p/ URLs are returned in payload order

#### Scenario: short token

- **WHEN** the chapter token uses the -ch- form instead of -chapter-
- **THEN** the same item shape is returned for the ch-N URL form

#### Scenario: missing colon

- **WHEN** the id is not a composite slug:token
- **THEN** the plugin returns {ok:false,error} naming the composite id contract

#### Scenario: no images

- **WHEN** the chapter page carries no /img/p/ paths
- **THEN** the plugin returns {ok:false,error}

### Requirement: REQ-SQ-5

The plugin SHALL support `genres` returning the labels from the site's filter select with counts stripped, excluding the empty "All genres" option.

#### Scenario: served genres only

- **WHEN** genres is called
- **THEN** 56 labels are returned with the trailing counts stripped

#### Scenario: archive resolves

- **WHEN** a returned genre is used as a search tag
- **THEN** the archive answers with matching cards rather than an empty list