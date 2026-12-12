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

### Requirement: REQ-PLUGINS-21

A SoloManga manifest title MUST produce a filesystem-safe title key that the host accepts, and every method MUST return that same key.

#### Scenario: SoloManga title key is reachable

- **WHEN** a SoloManga plugin answers search or detail
- **THEN** the id is a slug (`kaiji`), `/api/detail` answers ok, and `/view/manga` renders the title

#### Scenario: Punctuation collapses to single dashes

- **WHEN** the manifest title is `The Exiled Heavy Knight`
- **THEN** the slug is `the-exiled-heavy-knight` with no leading or trailing dash

### Requirement: REQ-PLUGINS-22

MangaCatalog search results MUST carry the title's cover once it is known, without fetching one page per row.

#### Scenario: Cold search grid

- **WHEN** no `cover:<slug>` memo exists yet
- **THEN** the cover is empty and the call succeeds

#### Scenario: Warm search grid

- **WHEN** the title was opened at least once
- **THEN** the item carries the memoized `og:image` url without an extra fetch

### Requirement: REQ-PLUGINS-23

SoloManga chapter numbering MUST apply the manifest's arc offsets, keyed by the bare arc slug.

#### Scenario: Arc offsets apply

- **WHEN** a SoloManga manifest declares `arc_offsets`
- **THEN** the chapter numbers are `offset + n` and the four Kaiji arcs do not collide

#### Scenario: Unknown arc is untouched

- **WHEN** the slug names an arc absent from `arc_offsets`
- **THEN** the scraped number is kept as-is

### Requirement: REQ-PLUGINS-24

The search page MUST probe `/plugin/<id>/genres` only for plugins that advertise the `genres` capability.

#### Scenario: Genre-less plugin

- **WHEN** the user selects a plugin whose capabilities omit `genres`
- **THEN** no `genres` request is made and the plugin's health stays `active`

#### Scenario: Genre plugin

- **WHEN** the plugin advertises `genres`
- **THEN** the chips render as before

### Requirement: REQ-PLUGINS-1

The mkissa plugin implements the AllAnime AA-crypto chain locally: bootstrap HMAC boot token, lane-key derivation, aaReq request attestation and AES-GCM response decryption, using the host.crypto/host.codecs cores.

#### Scenario: bootstrap derives lane keys

- **WHEN** the plugin bootstraps lane k9 with a computed HMAC boot header
- **THEN** mask + lane keys match the goldens; x-aa-boot matches the bundle output; bootstrap 200 with partB

#### Scenario: aaReq signs chapterPages

- **WHEN** a chapterPages GET carries the signed aaReq + x-build-id
- **THEN** live chapterPages GET returns 200 with a tobeparsed blob

#### Scenario: tobeparsed decrypts

- **WHEN** the plugin splits ver/iv/ct/tag and decrypts with the lane key
- **THEN** edges[].pictureUrls are absolute https URLs in reading order

### Requirement: REQ-PLUGINS-2

The mkissa plugin exposes search/detail/chapters/pages with the canonical ABI shapes; search and detail use plain persisted GET queries; chapters uses the inline POST query for availableChaptersDetail.

#### Scenario: search maps persisted query rows

- **WHEN** the host probes search?q=isekai&page=1
- **THEN** items carry id/name/cover/status/tags and total reflects the site pager

#### Scenario: detail reads the manga query

- **WHEN** the host probes detail with a manga id
- **THEN** name, authors, description, status and cover resolve; unknown passes as unknown

#### Scenario: chapters from availableChaptersDetail

- **WHEN** the host probes chapters with a manga id
- **THEN** ascending ids like <mangaId>/chapter-31-sub with numeric fields, decimal strings kept

### Requirement: REQ-PLUGINS-3

host.crypto gains aes_gcm_encrypt(iv_hex, plaintext, key_hex) -> ciphertext||tag hex, mirroring the decrypt core (GHASH + CTR machinery shared, tag verified against decrypt round-trip + NIST vector).

#### Scenario: encrypt core matches NIST vector

- **WHEN** aes_gcm_encrypt runs the NIST SP 800-38D single-block vector
- **THEN** the core reproduces the published ciphertext+tag

#### Scenario: encrypt/decrypt round-trip

- **WHEN** round-tripped through the existing decrypt core
- **THEN** aes_gcm_decrypt(aes_gcm_encrypt(iv, pt, key)) == pt; wrong tag yields nil