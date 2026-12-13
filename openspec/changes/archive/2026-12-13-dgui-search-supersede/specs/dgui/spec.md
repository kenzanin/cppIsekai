## ADDED Requirements

### Requirement: REQ-DGUI-46

The Search page MUST supersede an in-flight search when a new query is submitted, and MUST NOT publish a superseded reply.

#### Scenario: rapid queries each reach the daemon

- **WHEN** the user submits dungeon, isekai and hero in quick succession
- **THEN** all three requests reach the plugin and the grid ends on hero's rows

#### Scenario: late reply never overwrites the newest

- **WHEN** an older query answers after a newer one was submitted
- **THEN** the older envelope is discarded and searching stays true until the newest settles

#### Scenario: search affordances stay live

- **WHEN** a search is in flight
- **THEN** Enter and the Search button remain enabled so the newer query is not silently dropped

