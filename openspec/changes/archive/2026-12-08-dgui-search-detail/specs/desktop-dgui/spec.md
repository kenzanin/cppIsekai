## ADDED Requirements

### Requirement: REQ-DGUI-28

In the Search view a result card MUST open the Detail page when its cover or its title is clicked, exactly like a Library card, and the Open button MUST remain.

#### Scenario: cover click opens detail

- **WHEN** the user clicks the cover of a search result
- **THEN** Detail opens for that plugin and manga id

#### Scenario: title click opens detail

- **WHEN** the user clicks the title of a search result
- **THEN** Detail opens for that plugin and manga id

### Requirement: REQ-DGUI-29

The Detail view MUST remember the view it was opened from and its back control MUST return there: the label reads `< Search` when opened from Search and `< Library` otherwise.

#### Scenario: opened from search

- **WHEN** Detail was opened from a search result
- **THEN** the back control reads `< Search` and returns to the Search page with its results intact

#### Scenario: opened from library

- **WHEN** Detail was opened from a library card
- **THEN** the back control reads `< Library` and returns to the Library page

### Requirement: REQ-DGUI-30

When the title is not in the library the Detail view MUST offer an Add to Library control that POSTs /api/library with {plugin, slug, name, cover}; on success the page MUST treat the title as saved (pin, dim, migrate and enrich become enabled) and the library grid MUST refresh. Remove and Migrate MUST NOT be shown for an unsaved title.

#### Scenario: add a search result

- **WHEN** the user clicks Add to Library on a title that is not saved
- **THEN** POST /api/library stores the row, the status line reports the add, and the saved-only controls become enabled

#### Scenario: already saved

- **WHEN** the title is already in the library
- **THEN** the Add control is absent and Remove/Migrate are shown instead

