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

### Requirement: REQ-DGUI-33

The Search page pages through plugin results: when the plugin reports more hits than the cards shown, a Load more control fetches the next page and appends it instead of ending the result set at page 1.

#### Scenario: a paged query appends the next page

- **WHEN** a search returns 20 items with total 922 and the user clicks Load more
- **THEN** the next page is requested with page=2 and its items are appended after the existing 20, so the grid shows 40 cards

#### Scenario: the control disappears on the last page

- **WHEN** the items shown reach the reported total
- **THEN** no Load more control is drawn

#### Scenario: a new search restarts at page 1

- **WHEN** the user searches again or switches plugin
- **THEN** the results are replaced with page 1 of the new query and the paging cursor resets

### Requirement: REQ-DGUI-34

The reader canvas offers a visible, clickable way back to the Detail page once the reader steps past the last page of the last chapter, independent of the chrome bar. A chapter end that has a next chapter does not draw the canvas exit: the chrome Next Chapter control covers that step.

#### Scenario: the finished title shows the exit

- **WHEN** the reader steps past the last page of the last chapter and the finished-title overlay is shown
- **THEN** a Back to Detail pill is drawn over the canvas bottom-right and clicking it returns to Detail for the same title

#### Scenario: a chapter end with a next chapter shows no exit

- **WHEN** the visible screen ends a chapter that has a following chapter
- **THEN** no canvas pill is drawn and the chrome Next Chapter control carries the step

#### Scenario: a mid-chapter page shows no exit

- **WHEN** the visible screen is not the end of the title
- **THEN** no pill is drawn and the canvas keeps its tap zones unchanged

#### Scenario: the exit works while chrome is hidden

- **WHEN** the user hid the chrome bar and reaches the end of the title
- **THEN** the pill is still drawn and still clickable
### Requirement: REQ-DGUI-35

The Settings knob form fills the content area instead of reserving an empty footer band at the bottom.

#### Scenario: the form reaches the bottom edge

- **WHEN** the Settings page is rendered
- **THEN** the knob child is sized to the remaining height and no blank band is left below it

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