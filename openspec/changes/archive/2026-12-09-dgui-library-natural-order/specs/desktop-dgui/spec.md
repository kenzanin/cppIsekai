## MODIFIED Requirements

### Requirement: REQ-DGUI-25

The Library page SHALL render every saved title, pinned or not, in one grid ordered by the active sort key only, with pinned titles marked by their PIN chip; the Pinned page SHALL render only pinned titles. Both pages SHALL keep the shared filter/sort toolbar and pagination, and the Library page SHALL page its whole row set so a duplicate cluster is never split across pages.

#### Scenario: library page includes pinned

- **WHEN** the user opens Library with 43 pinned and 367 non-pinned titles
- **THEN** the grid shows all 410 in the active sort order, the pinned ones carrying the PIN chip

#### Scenario: pinned page lists only pinned

- **WHEN** the user opens Pinned
- **THEN** every rendered card is a pinned title and the toolbar filters/sort still apply

#### Scenario: duplicate cluster stays on one page

- **WHEN** a dup cluster has one pinned and one non-pinned member and the Dup filter is on
- **THEN** both members render on the Library page together

