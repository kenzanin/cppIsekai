## ADDED Requirements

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

### Requirement: REQ-PLUGINS-24

The search page MUST probe `/plugin/<id>/genres` only for plugins that advertise the `genres` capability.

#### Scenario: Genre-less plugin

- **WHEN** the user selects a plugin whose capabilities omit `genres`
- **THEN** no `genres` request is made and the plugin's health stays `active`

#### Scenario: Genre plugin

- **WHEN** the plugin advertises `genres`
- **THEN** the chips render as before

## MODIFIED Requirements

### Requirement: REQ-PLUGINS-23

SoloManga chapter numbering MUST apply the manifest's arc offsets, keyed by the bare arc slug.

#### Scenario: Arc offsets apply

- **WHEN** a SoloManga manifest declares `arc_offsets`
- **THEN** the chapter numbers are `offset + n` and the four Kaiji arcs do not collide

#### Scenario: Unknown arc is untouched

- **WHEN** the slug names an arc absent from `arc_offsets`
- **THEN** the scraped number is kept as-is

