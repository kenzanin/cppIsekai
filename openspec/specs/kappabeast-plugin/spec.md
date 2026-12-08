# kappabeast-plugin Specification

## Requirements


### Requirement: REQ-KAPPABEAST-1

The plugin SHALL support `search` via `GET /api/content/mangas` with an `X-API-Key` header, returning ok-shaped `{items,total,pages,page}` with the title slug as `id`, the cleaned title as `name`, the `large` cover format as an absolute Strapi url, normalized `manga_status`, and a description.

#### Scenario: title query

- **WHEN** search is called with title=monster
- **THEN** one item is returned with its slug id, cleaned name and an absolute https://strapi.kappabeast.com cover

#### Scenario: no matches

- **WHEN** the query matches nothing
- **THEN** the response is ok-shaped with total 0 and pages 0

#### Scenario: pagination

- **WHEN** search is called with page=2 and limit=10
- **THEN** pagination[page] and pagination[pageSize] reach the URL and total/pages come from meta.pagination

### Requirement: REQ-KAPPABEAST-2

The plugin SHALL support `detail` for params `id` naming either the slug or the documentId, resolving slug first and falling back to documentId, and returning name, description, absolute cover, normalized status, category names as tags and the series url.

#### Scenario: slug id

- **WHEN** detail is called with id=Animagami
- **THEN** the title resolves and its five category names come back as tags

#### Scenario: documentId id

- **WHEN** detail is called with a 24-character documentId
- **THEN** the same title is returned

#### Scenario: pasted url

- **WHEN** id is https://kappabeast.com/series/Animagami
- **THEN** the slug is extracted and the title resolves

#### Scenario: no categories

- **WHEN** the title carries no category
- **THEN** tags is empty rather than invented

### Requirement: REQ-KAPPABEAST-3

The plugin SHALL support `chapters` by resolving the title to its documentId and paging `GET /api/content/chapters` filtered on `filters[manga][documentId][$eq]` with `sort[0]=number:asc`, each entry carrying the chapter documentId as `id`, numeric `number`, `title`, epoch `release_at` and the site's reader url.

#### Scenario: ascending list

- **WHEN** chapters is called for the reference title
- **THEN** 71 entries are returned in ascending number order from 1 to 70

#### Scenario: chapter id is the documentId

- **WHEN** an entry is passed back to pages as ch_id
- **THEN** pages resolves that chapter

#### Scenario: numeric url

- **WHEN** a chapter url is built
- **THEN** the number renders as an integer (1, not 1.0)

### Requirement: REQ-KAPPABEAST-4

The plugin SHALL support `pages` for params `id` (the chapter documentId), parsing the chapter's `htmlContent` for blogger `<img src>` urls in document order, rewriting the `/s<width>/` segment to `/s0/`, and returning them deduplicated; a chapter with no images SHALL be an error, not an empty success.

#### Scenario: html pages

- **WHEN** pages is called for chapter 1 of the reference title
- **THEN** 43 full-size blogger urls are returned in reading order

#### Scenario: width rewritten

- **WHEN** the html carries /s400/ and /s2540/
- **THEN** every returned url carries /s0/ and no /s400/ or /s2540/ remains

#### Scenario: unknown chapter

- **WHEN** pages is called with an id that resolves to no chapter
- **THEN** the response is ok:false with 'chapter not found'

### Requirement: REQ-KAPPABEAST-5

The plugin SHALL support `genres` as the sorted union of category names across all titles, because the site exposes no category endpoint.

#### Scenario: derived list

- **WHEN** genres is called
- **THEN** 27 sorted category names are returned

#### Scenario: genre filter

- **WHEN** search is called with tags=Fantasy
- **THEN** filters[category][name][$in][0] reaches the URL and only Fantasy titles return

#### Scenario: multi genre

- **WHEN** search is called with tags=Fantasy,Monsters
- **THEN** two indexed $in filters reach the URL