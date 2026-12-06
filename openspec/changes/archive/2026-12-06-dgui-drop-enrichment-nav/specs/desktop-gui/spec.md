## MODIFIED Requirements

### Requirement: REQ-DGUI-05

The desktop GUI MUST expose the migrate flow as a sidebar view via the existing daemon JSON endpoints. Enrichment MUST NOT be a top-level sidebar view: per-title enrichment stays reachable from the Detail view (Alt Detail / Alt Cover candidates, apply, reset).

#### Scenario: Migrate in the desktop GUI

- **WHEN** The user migrates a title to another plugin
- **THEN** The view posts the migration, refreshes the library, and reports the outcome

#### Scenario: Enrichment is per-title only

- **WHEN** The user opens the desktop sidebar
- **THEN** No Enrichment entry is listed; enrichment is reached from the Detail view of a title

#### Scenario: Enrichment endpoints unchanged

- **WHEN** The Detail view requests enrichment candidates or resets a choice
- **THEN** The same /api/enrichment endpoints answer as before

