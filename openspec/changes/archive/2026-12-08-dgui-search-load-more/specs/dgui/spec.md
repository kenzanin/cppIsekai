## ADDED Requirements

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

