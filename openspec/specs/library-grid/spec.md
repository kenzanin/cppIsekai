# library-grid Specification

## Requirements


### Requirement: plugin-overlay-display-name

The library grid cover overlay SHALL show the plugin display name when available, while all filtering, sharing and image/logo routing continue to use the stable plugin id.

#### Scenario: registered plugin

- **WHEN** a saved title belongs to a registered plugin with a name
- **THEN** the cover overlay label shows that plugin name

#### Scenario: unknown plugin

- **WHEN** the plugin id is missing from the registry or has no name
- **THEN** the overlay falls back to the plugin id

#### Scenario: filter click

- **WHEN** the user clicks the plugin overlay
- **THEN** grid filtering and shareable URL still use the plugin id