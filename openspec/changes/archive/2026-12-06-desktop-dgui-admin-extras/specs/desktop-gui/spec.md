## ADDED Requirements

### Requirement: REQ-DGUI-05

The desktop GUI MUST expose the enrichment wizard and the migrate flow, matching the Web UI's capabilities via the existing daemon JSON endpoints.

#### Scenario: Enrichment in the desktop GUI

- **WHEN** The user opens enrichment for a title
- **THEN** The view lists candidates from the daemon, applies a chosen cover/metadata, and resets the choice

#### Scenario: Migrate in the desktop GUI

- **WHEN** The user migrates a title to another plugin
- **THEN** The view posts the migration, refreshes the library, and reports the outcome

