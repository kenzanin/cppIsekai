## ADDED Requirements

### Requirement: REQ-DGUI-12

The Detail view MUST render the manga title exactly once, in the metadata card. Its action bar MUST present every per-title action as an icon-only button whose full label is the hover tooltip, matching the Web detail's icon actions: refresh, export CBZ, clear this title's image cache, migrate, remove (after a separator), and on the read row start/continue reading, mark all read, clear read, pin, dim cover, alt detail and alt cover. A disabled action's tooltip MUST state why it is unavailable.

#### Scenario: Title is rendered once

- **WHEN** The user opens a title whose name is long enough to wrap
- **THEN** The name appears only in the metadata card and no header copy overlaps the action buttons

#### Scenario: Icon actions carry the full text

- **WHEN** The user hovers an action icon
- **THEN** A tooltip shows the action's full description

#### Scenario: Disabled icons explain themselves

- **WHEN** The user hovers an action that is disabled for the current title
- **THEN** The tooltip says why, for example that the title must be saved to the library first

#### Scenario: Remove stays separated from the safe actions

- **WHEN** The action bar is rendered
- **THEN** A separator sits between the migrate icon and the destructive remove icon

## MODIFIED Requirements

### Requirement: REQ-DGUI-05

The desktop GUI MUST expose the migrate flow for the title currently open in Detail, via a modal opened from the Detail action bar and the existing daemon /api/migrate endpoint. Migrate MUST NOT be a top-level sidebar view. Enrichment MUST NOT be a top-level sidebar view either: per-title enrichment stays reachable from the Detail view (Alt Detail / Alt Cover candidates, apply, reset).

#### Scenario: Migrate in the desktop GUI

- **WHEN** The user opens the migrate action for a title in Detail and picks a target plugin and slug
- **THEN** The modal posts the migration, refreshes the library, and reports the outcome

#### Scenario: Migrate is not a sidebar entry

- **WHEN** The user opens the desktop sidebar
- **THEN** No Migrate entry is listed; migration is reached from the Detail action bar

#### Scenario: Migrate needs a saved title

- **WHEN** The open title is not in the library
- **THEN** The migrate action is disabled and its tooltip says the title must be saved first

#### Scenario: Enrichment is per-title only

- **WHEN** The user opens the desktop sidebar
- **THEN** No Enrichment entry is listed; enrichment is reached from the Detail view of a title

#### Scenario: Enrichment endpoints unchanged

- **WHEN** The Detail view requests enrichment candidates or resets a choice
- **THEN** The same /api/enrichment endpoints answer as before

