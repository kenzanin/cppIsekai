# mangataro-plugin Specification

## Requirements


### Requirement: REQ-MANGATARO-1

search posts the site's JSON browse payload (page, search, genres, years, types, statuses, sort, genreMatchMode) to /wp-json/manga/v1/load. The endpoint returns a fixed 24 rows per page and ignores limit, so the host (page, limit) window maps onto the site page that covers it plus the row offset inside; items carry the /manga/ slug as id, the cleaned title, the absolute cover and the normalized status. The site publishes no result count anywhere (the SSR search page has none), so total is a lower bound: offset + shown, plus one limit-sized step while the last site page came back full.

#### Scenario: window straddles site pages

- **WHEN** search page=2 limit=12
- **THEN** site page 1 rows 12..23 are sliced out and ok is true

#### Scenario: past the end is empty

- **WHEN** search page beyond the last site page
- **THEN** items is empty and total equals the offset

#### Scenario: genre filter by name

- **WHEN** tags=Isekai
- **THEN** the request carries genres=["3"] and unknown names are dropped

### Requirement: REQ-MANGATARO-2

detail reads the server-rendered /manga/<slug> page: name from the line-clamp-2 h1 (the site renders two h1s), cover from og:image, status from the [data-status] attribute normalized through host.text.normalize_status, tags from the /tag/ chips deduped in document order, description from #description-content-tab and authors from the credits row (one combined Author & Artist line, split on commas).

#### Scenario: detail facts

- **WHEN** detail id=<slug>
- **THEN** name, cover, status, tags, authors and description are populated and ok is true

### Requirement: REQ-MANGATARO-3

chapters fetches the manga page for its data-manga-id, then calls /auth/manga-chapters with the site's client-side token md5(ts .. "mng_ch_" .. YYYYMMDDHH in UTC)[:16], reproduced host-side from host.now() plus the UTC hour off the epoch. Rows carry the numeric chapter number via host.text.chapter_num, the cleaned title and a relative date parsed by host.text.date_epoch; output sorts ascending by number.

#### Scenario: token matches the site

- **WHEN** the captured HAR ts/token pairs are replayed
- **THEN** md5(ts .. mng_ch_ .. YYYYMMDDHH) first 16 hex chars equal the recorded _t

#### Scenario: ascending order

- **WHEN** the API returns chapters newest first
- **THEN** the plugin output is sorted by number ascending

### Requirement: REQ-MANGATARO-4

pages takes the numeric tail of the chapter id and reads /auth/chapter-content?chapter_id=<id>, returning the images array as-is. The image host (mangataro.yachts) serves 200 with or without a Referer, so no image_referer special-case is needed.

#### Scenario: pages for a chapter

- **WHEN** pages id=491704
- **THEN** the ordered image urls are returned and ok is true

#### Scenario: id without a numeric tail

- **WHEN** pages id is not chapter-id shaped
- **THEN** ok is false with a mangataro error

### Requirement: REQ-MANGATARO-5

genres derives the filter vocabulary from the /browse page's chips: data-value="<id>" plus the label, keeping only ids below 2000 (the site's canonical taxonomy; 2xxx/4xxx/7xxx are user tags). The chip parse yields the whole match at m[1], so the captures start at m[2]. The parsed table is memoised for the life of the runtime.

#### Scenario: chip parse offsets

- **WHEN** a chip carries data-value="3" and the label Isekai
- **THEN** the id is 3, not the whole match

#### Scenario: user tags filtered

- **WHEN** a chip carries a 4-digit id
- **THEN** it is not offered as a genre