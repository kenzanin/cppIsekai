## ADDED Requirements

### Requirement: REQ-DGUI-24

The sidebar SHALL show a library summary (total titles, pinned, duplicates, done, unread) and one row per plugin present in the saved library with its title count, and clicking a summary card or plugin row SHALL drive the library filter.

#### Scenario: summary reflects the saved library

- **WHEN** GET /api/library returns rows
- **THEN** the sidebar shows the row count, pinned count, duplicate-cluster count, done count, unread count, and one row per plugin with its title count

#### Scenario: plugin row filters the grid

- **WHEN** the user clicks a plugin row in the sidebar
- **THEN** the Library page shows only that plugin's titles and the row is highlighted as active

#### Scenario: duplicates card filters clusters

- **WHEN** the user clicks the duplicates card
- **THEN** the grid shows only titles with a duplicate cluster and sorts by cluster

### Requirement: REQ-DGUI-25

Pinned titles SHALL render on their own page (nav entry Pinned), separate from the Library page, which SHALL render only non-pinned titles; both pages SHALL keep the shared filter/sort toolbar and pagination.

#### Scenario: pinned page lists only pinned

- **WHEN** the user opens Pinned
- **THEN** every rendered card is a pinned title and the toolbar filters/sort still apply

#### Scenario: library page excludes pinned

- **WHEN** the user opens Library
- **THEN** no pinned title appears in the grid

