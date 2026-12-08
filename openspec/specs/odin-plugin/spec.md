# odin-plugin Specification

## Requirements


### Requirement: REQ-ODIN-1

The plugin SHALL support `search` via the site's server-rendered `GET /?s=<q>&post_type=wp-manga` page (and `/manga-genre/<slug>/` archives when `tags` is set), returning ok-shaped `{items,total}` with the manga slug as `id`, the unescaped anchor title as `name`, and the absolute CDN cover. Page 2+ SHALL be requested as `&paged=N` for search and `/page/N/` for genre archives.

#### Scenario: html search

- **WHEN** the plugin is called with method search and title=dungeon
- **THEN** the response is ok-shaped with 18 items, each carrying slug id, unescaped title and absolute cdn cover

#### Scenario: genre archive

- **WHEN** the plugin is called with method search and tags=Romance
- **THEN** the item-default cards are parsed by the same anchor shape and returned as {items,total}

#### Scenario: paging

- **WHEN** page=2 is passed
- **THEN** the URL carries &paged=N (search) or /page/N/ (genre) and the next page's cards are returned

#### Scenario: no matches

- **WHEN** the query matches nothing
- **THEN** the response is {ok:true,data:{items:[],total:0}}

### Requirement: REQ-ODIN-2

The plugin SHALL support `detail` for params `id` (slug), returning name from the post-title h1, absolute cover from summary_image, normalized status from the post-status Status row, genre links as tags, and the description-summary text with HTML stripped and whitespace collapsed.

#### Scenario: full detail

- **WHEN** detail is called for i-have-an-apocalyptic-dungeon
- **THEN** name, cover, normalized status, genre tags and the summary text are returned

#### Scenario: no genres

- **WHEN** the title page carries no genres-content block
- **THEN** tags is an empty list, not an invented one

#### Scenario: empty id

- **WHEN** id is an empty string
- **THEN** the response is ok-shaped with empty fields and the site URL, no fetch is made

### Requirement: REQ-ODIN-3

The plugin SHALL support `chapters` via `POST /manga/<slug>/ajax/chapters/` with an xmlhttprequest header, returning one item per `li.wp-manga-chapter` with a composite `slug:chapterId` id, numeric `number`, label `title`, and `release_at` as unix seconds parsed from the row's `d/m/Y` date (`0` when absent). Results SHALL be sorted ascending by number.

#### Scenario: ajax list

- **WHEN** chapters is called for i-have-an-apocalyptic-dungeon
- **THEN** 60 items are returned with composite `slug:chapter-N` ids, ascending numbers and unix-second release_at from the d/m/Y date

#### Scenario: ajax disabled

- **WHEN** the ajax endpoint returns no chapter rows
- **THEN** the detail page's chapter links are parsed instead and the same item shape is returned

### Requirement: REQ-ODIN-4

The plugin SHALL support `pages` keyed by the composite `slug:chapterId`, returning the trimmed absolute URLs of `img.wp-manga-chapter-img` (data-src first, then src) in document order.

#### Scenario: page list

- **WHEN** pages is called with slug:chapter-1
- **THEN** 5 absolute cdn webp URLs are returned in document order with no leading whitespace

#### Scenario: missing colon

- **WHEN** the id is not a composite slug:chapterId
- **THEN** the plugin returns {ok:false,error} naming the composite id contract

#### Scenario: no images

- **WHEN** the chapter page carries no wp-manga-chapter-img
- **THEN** the plugin returns {ok:false,error}

### Requirement: REQ-ODIN-5

The plugin SHALL support `genres` returning only the genre archives the site actually serves: Romance, Shoujo, Shounen and Webtoon.

#### Scenario: served genres only

- **WHEN** genres is called
- **THEN** the list is Romance, Shoujo, Shounen and Webtoon

#### Scenario: archive resolves

- **WHEN** a returned genre is used as a search tag
- **THEN** the archive answers 200 with manga cards rather than a 404 page