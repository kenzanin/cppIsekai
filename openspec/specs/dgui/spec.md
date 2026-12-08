# dgui Specification

## Requirements


### Requirement: REQ-DGUI-32

A finished migration must drop the pending source: after the replacement succeeds, migrating() is false so the Search banner disappears and Detail offers the exchange control again.

#### Scenario: successful migrate drops the pending source

- **WHEN** POST /api/migrate returns ok and the render thread applies the result
- **THEN** state.migrating() is false, the Search banner is gone, and a new migration can be started for another title

#### Scenario: a failed migrate keeps the pending source

- **WHEN** POST /api/migrate returns an error
- **THEN** the pending source stays so the user can retry with another candidate