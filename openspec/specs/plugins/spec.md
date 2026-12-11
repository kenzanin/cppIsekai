# plugins Specification

## Requirements


### Requirement: REQ-PLUGINS-ATSUMARU-ORDER

The atsumaru plugin MUST return chapter pages in reading order: ascending numeric file stem when every page name carries one, otherwise the payload array order.

#### Scenario: numeric stems reorder a shuffled payload

- **WHEN** readChapter.pages arrives with stems 27,8,19 and numbers 0,1,2
- **THEN** pages are returned as 8,19,27

#### Scenario: hash names keep payload order

- **WHEN** readChapter.pages carries hash-named avif files
- **THEN** the returned order equals the array order

#### Scenario: equal keys are stable

- **WHEN** two pages share the same order key
- **THEN** the earlier payload index comes first, so repeated calls agree

### Requirement: REQ-PLUGINS-CHAPTERS-ASC

A plugin that declares the `chapters` capability MUST return its chapter list ordered ascending by numeric `number`, chapter 1 first, whatever order the source site renders; rows sharing a number MAY keep any stable order. Sorting is the plugin's responsibility: the host SHALL NOT re-sort the list, and it SHALL log a warning naming the plugin when a chapters response is not ascending.

#### Scenario: Source renders newest-first

- **WHEN** a plugin parses a chapter list the site renders newest-first
- **THEN** the returned data is ascending by number, chapter 1 first

#### Scenario: Source renders in no particular order

- **WHEN** a plugin parses a list whose document order is arbitrary
- **THEN** the plugin sorts it explicitly before returning, chapter 1 first

#### Scenario: Response arrives unsorted

- **WHEN** a plugin returns chapters that are not ascending by number
- **THEN** the host logs a warning naming the plugin and serves the list unchanged

#### Scenario: Rows share a number

- **WHEN** several group uploads carry the same chapter number
- **THEN** the rows stay adjacent and the list is still non-decreasing

### Requirement: REQ-PLUGINS-THEME-CATALOG

A MangaCatalog-family plugin serves every title a franchise site carries, detecting the site's chapter-list and page-image markup generation without per-site configuration.

#### Scenario: generation auto-detected

- **WHEN** the site runs the Tailwind grid, the hashed-id list, or the table markup
- **THEN** the engine picks the matching selector and returns rows

#### Scenario: negative control

- **WHEN** the grid selector is tried against a hashed-id site
- **THEN** it yields zero rows so the next generation is tried

#### Scenario: multi-title site

- **WHEN** the manifest lists several titles (main run, colored, spin-offs)
- **THEN** search matches name or slug and each title resolves to its own chapters

#### Scenario: page images by marker

- **WHEN** the chapter page uses js-page, pages__img, or alt="... Page N"
- **THEN** the matching marker selects the pages and lazy attributes resolve

### Requirement: REQ-PLUGINS-THEME-MONOCHROME

The MonochromeCMS plugin reads the JSON API only and derives page urls from the chapter id.

#### Scenario: page urls derived

- **WHEN** a chapter id carries manga, chapter, version and length
- **THEN** pages returns exactly length urls of the form /media/<manga>/<chapter>/<n>.jpg?version=<version>

#### Scenario: malformed id

- **WHEN** the chapter id lacks the quartet
- **THEN** pages returns an empty list and never guesses a url

#### Scenario: integral numbers

- **WHEN** the API hands a chapter number back as a float
- **THEN** the title reads Chapter 12, not Chapter 12.0

### Requirement: REQ-PLUGINS-THEME-SOLO

A SoloManga-family plugin answers search/detail/chapters/pages from a single-franchise WordPress blog whose title page carries the chapter list and whose chapter page carries the page images.

#### Scenario: chapter numbers come from the anchor text

- **WHEN** the slug and the anchor text disagree (maid-sama-chapter-59-5 labelled Chapter 60)
- **THEN** the number is taken from the anchor text, not the slug

#### Scenario: arc offsets apply

- **WHEN** a site reuses chapter numbers across arcs (Kaiji)
- **THEN** each arc's offset from the manifest is added, chapter 0 stays 0, and the list is ascending

#### Scenario: lazy images resolve

- **WHEN** an <img> carries a data: placeholder plus data-src/data-lazy-src/srcset
- **THEN** the real url wins and the placeholder never appears in the page list

#### Scenario: site chrome never becomes a page

- **WHEN** the document carries header art, branding, avatar or logo images
- **THEN** they are dropped by the tag denylist

#### Scenario: a stub chapter is followed once

- **WHEN** the chapter page carries no images but links to another chapter
- **THEN** that link is fetched once and its images returned