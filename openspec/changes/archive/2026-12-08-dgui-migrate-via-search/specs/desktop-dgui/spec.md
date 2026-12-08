## ADDED Requirements

### Requirement: REQ-DGUI-31

The migrate search page MUST name the saved entry being replaced, MUST offer a cancel control that clears the migration, and MUST NOT offer a Save control on its result cards: a candidate is reached through Open/Migrate here, never added as a second entry. A candidate already in the library MUST NOT offer Migrate here.

#### Scenario: cancel clears the migration

- **WHEN** the user clicks cancel on the migrate banner
- **THEN** the migration state is dropped and the Search view behaves as a plain search again

#### Scenario: no save control while migrating

- **WHEN** the migrate search page draws its result cards
- **THEN** each card offers only Open

#### Scenario: already saved candidate

- **WHEN** a candidate opened from the migrate search page is already in the library
- **THEN** no Migrate here control is offered

## MODIFIED Requirements

### Requirement: REQ-DGUI-05

The desktop GUI MUST expose the migrate flow for the saved title open in Detail: its migrate action MUST open the Search view in migrate mode with the title pre-filled in the query box, so the user searches each enabled plugin for the replacement. Opening a candidate's Detail from that search MUST offer Migrate here in place of Add to Library, which POSTs /api/migrate with the source pair and the candidate pair and, on success, returns to the Library with a refreshed grid. Migrate MUST NOT be a top-level sidebar view. Enrichment MUST NOT be a top-level sidebar view either: per-title enrichment stays reachable from the Detail view (Alt Detail / Alt Cover candidates, apply, reset).

#### Scenario: migrate action opens the prefilled search

- **WHEN** the user clicks the migrate action on a saved title in Detail
- **THEN** the Search view opens in migrate mode with that title already in the query box and a banner naming the entry being replaced

#### Scenario: candidate offers migrate here

- **WHEN** the user opens a search result from the migrate search page
- **THEN** its Detail page shows Migrate here instead of Add to Library

#### Scenario: migration succeeds

- **WHEN** the user clicks Migrate here
- **THEN** POST /api/migrate rekeys the entry, the source title is gone from the library, and the GUI returns to the Library with a refreshed grid

#### Scenario: the source is not its own target

- **WHEN** Detail shows the title being replaced
- **THEN** no Migrate here control is offered for it

#### Scenario: migrate is not a sidebar entry

- **WHEN** the user opens the desktop sidebar
- **THEN** no Migrate entry is listed; migration is reached from the Detail action bar

#### Scenario: enrichment is per-title only

- **WHEN** the user opens the desktop sidebar
- **THEN** no Enrichment entry is listed; enrichment is reached from the Detail view of a title

