## ADDED Requirements

### Requirement: REQ-LIBGRID-PIN

The web Library grid SHALL render saved titles in one grid where pinned rows are marked by a PIN chip, and SHALL provide a Pinned view that narrows the same row set to pinned rows only; pagination SHALL cover the whole visible row set.

#### Scenario: library page includes pinned

- **WHEN** the user opens Library with 57 pinned and 466 non-pinned titles
- **THEN** the grid shows all 523 in the active sort order, pinned ones carrying the PIN chip

#### Scenario: pinned view lists only pinned

- **WHEN** the user switches to the Pinned view
- **THEN** every rendered card is pinned and the toolbar filters and sort still apply

#### Scenario: pinned view is paged

- **WHEN** 57 pinned titles match and 30 fit one page
- **THEN** only the first page of pinned covers is rendered, not all 57

#### Scenario: pinned view is shareable

- **WHEN** the Pinned view is active
- **THEN** the URL carries pin=1 and reloading it restores the view

