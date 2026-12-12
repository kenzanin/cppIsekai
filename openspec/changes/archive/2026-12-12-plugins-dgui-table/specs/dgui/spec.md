## ADDED Requirements

### Requirement: REQ-DGUI-43

The Plugins view SHALL render its filtered plugin rows in two side-by-side Resizable tables that split the ranked row set column-major (first half left, remainder right), each table carrying a leading row-number column (1..n in filtered order), and the Plugin name column SHALL stretch to absorb leftover width so the page no longer collapses to a half-width table.

#### Scenario: two tables split the rows column-major

- **WHEN** the plugins view renders more than one plugin
- **THEN** the first ceil(n/2) ranked rows render in the left table and the rest in the right table with the # sequence continuing across the split

#### Scenario: columns are user-resizable and the page fills the width

- **WHEN** the view renders
- **THEN** the Plugin column absorbs the leftover width, both tables fill the content region edge to edge, and a dragged column width persists for the session

#### Scenario: row numbers follow the filtered order

- **WHEN** a filter is active
- **THEN** the left table starts at 1 and the right table continues the sequence as the fuzzy filter changes the visible set

### Requirement: REQ-DGUI-44

The Plugins view rows SHALL cap over-wide plugin names (REQ-DGUI-40 clip style) with the full name on hover; clicking a name SHALL switch to the Library view filtered by that plugin; clicking a logo SHALL open the plugin website from /api/plugins in the system browser, ignoring non-http(s) URLs.

#### Scenario: long name is capped with a tooltip

- **WHEN** a plugin name is wider than the Plugin column
- **THEN** the name renders capped with trailing dots (clip_text) and the full name appears in a hover tooltip

#### Scenario: short name unchanged

- **WHEN** a plugin name fits the column
- **THEN** the name renders unchanged with no tooltip

#### Scenario: name click opens the library filtered by that plugin

- **WHEN** the user clicks a plugin name
- **THEN** the active view switches to Library with that plugin as the plugin filter

#### Scenario: logo click opens the source website

- **WHEN** the user clicks a plugin logo and the manifest exposes a website
- **THEN** the system browser opens the plugin website URL from /api/plugins via xdg-open

#### Scenario: unsafe website URL is ignored

- **WHEN** the exposed website is not an http(s) URL
- **THEN** the click is ignored

