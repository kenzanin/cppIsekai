## ADDED Requirements

### Requirement: REQ-DGUI-36

The Detail chapter table keeps its per-chapter cached counters live while the prefetch worker is filling them: while Detail is the active view, the counters are re-read from /chapter/state on a bounded interval instead of only once after a reader position save.

#### Scenario: counters follow the prefetch spill

- **WHEN** the reader sits on the last page of chapter N, the prefetch window spills into chapter N+1, and the user returns to Detail
- **THEN** the cached counter for chapter N+1 advances as its files land, without any further user action

#### Scenario: polling stops when Detail is not the active view

- **WHEN** the user navigates to Library, Search, or Reader
- **THEN** no /chapter/state poll is issued from Detail

#### Scenario: polling stops once the counters settle

- **WHEN** the counters have not moved for the whole grace window
- **THEN** the poll disarms and the loop goes back to sleeping on glfwWaitEvents

#### Scenario: a failed poll keeps the last known counters

- **WHEN** the poll request fails or the daemon is unreachable
- **THEN** the table keeps the counters it already has and shows no error banner

#### Scenario: polling does not disturb row controls

- **WHEN** a poll lands while a skip or read toggle is pending
- **THEN** the pending toggle keeps its state and the polled counters merge without clearing it

