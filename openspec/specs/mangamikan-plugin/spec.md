# mangamikan-plugin Specification

## Requirements


### Requirement: REQ-MANGAMIKAN-1

The plugin SHALL support `search` via mangamikan's `/quick-search` JSON endpoint, returning ok-shaped `{items,total}` with `id`/`slug`, name (HTML stripped), absolute cover, absolute url and normalized status, and SHALL return an empty success for a query with no matches.

#### Scenario: json search

- **WHEN** the plugin is called with method search and q=dungeon
- **THEN** the daemon renders result cards with absolute covers served through /cache/img

#### Scenario: empty result

- **WHEN** the query matches nothing
- **THEN** the response is {ok:true,data:{items:[],total:0}} and no error is logged

#### Scenario: upstream failure

- **WHEN** the quick-search request fails
- **THEN** the plugin returns {ok:false,error:"fetch failed"}

### Requirement: REQ-MANGAMIKAN-2

The plugin SHALL support `detail` for params `id` (slug or any URL containing `/title/<slug>`), returning name with the site title suffix removed, description, absolute cover, normalized status and genre links as tags.

#### Scenario: suffix stripped

- **WHEN** the title page's og:title is 'Tower Dungeon · MANGAMIKAN'
- **THEN** the stored and displayed name is 'Tower Dungeon'

#### Scenario: missing status

- **WHEN** the title page carries no status field
- **THEN** status is the unknown value, not an invented one

#### Scenario: slug from url

- **WHEN** id is passed as a full title URL
- **THEN** the slug is extracted and the detail request uses /title/<slug>

### Requirement: REQ-MANGAMIKAN-3

The plugin SHALL support `chapters` returning one item per `data-chapter-row`, each with the numeric chapter `id` (`ch_id`), `number`, `title`, absolute `url` and `release_at` from the row's `<time datetime>`, sorted ascending by number.

#### Scenario: chapter ids present

- **WHEN** chapters is called for tower-dungeon
- **THEN** every item carries a numeric ch_id that /read/<ch_id> accepts

#### Scenario: ordering

- **WHEN** the title page lists rows newest first
- **THEN** the returned list is ascending by chapter number

### Requirement: REQ-MANGAMIKAN-4

The plugin SHALL support `pages` keyed by chapter id, returning only `/mangas/` image URLs, de-duplicated and ordered by their `/p<NN>` component, and SHALL support `genres` as an empty success because the site exposes no genre list.

#### Scenario: page list

- **WHEN** pages is called for chapter 35903
- **THEN** 82 unique page URLs are returned in reading order and the reader shows p 1 / 82p with no broken images

#### Scenario: thumbnails excluded

- **WHEN** the chapter page embeds non-page images
- **THEN** those URLs are absent from the returned list

#### Scenario: genres empty

- **WHEN** the host asks the plugin for genres
- **THEN** it answers {ok:true,data:{}} without a warning

### Requirement: REQ-MANGAMIKAN-5

The plugin folder SHALL carry a manifest with id/name/runtime/capabilities plus user_agent and image_referer, and a logo image served at `/plugin/mangamikan/logo` and rendered next to the plugin name in the UI.

#### Scenario: logo served

- **WHEN** a browser requests /plugin/mangamikan/logo
- **THEN** the logo bytes are returned and the plugin list shows it next to 'MangaMikan'

#### Scenario: capabilities declared

- **WHEN** the daemon loads the plugin directory
- **THEN** search, detail, chapters and pages are registered for the lua runtime under api 1