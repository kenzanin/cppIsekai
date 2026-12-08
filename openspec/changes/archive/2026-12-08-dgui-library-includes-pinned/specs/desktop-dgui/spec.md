## MODIFIED Requirements

### Requirement: REQ-DGUI-25

The Library page SHALL render every saved title, pinned or not, in one grid with pinned titles ordered above the active sort key and marked by their PIN chip; the Pinned page SHALL render only pinned titles. Both pages SHALL keep the shared filter/sort toolbar and pagination, and the Library page SHALL page its whole row set so a duplicate cluster is never split across pages.

#### Scenario: library page includes pinned

- **WHEN** the user opens Library with 43 pinned and 367 non-pinned titles
- **THEN** the grid shows all 410, the pinned ones first, each carrying the PIN chip

#### Scenario: pinned page lists only pinned

- **WHEN** the user opens Pinned
- **THEN** every rendered card is a pinned title and the toolbar filters/sort still apply

#### Scenario: duplicate cluster stays on one page

- **WHEN** a dup cluster has one pinned and one non-pinned member and the Dup filter is on
- **THEN** both members render on the Library page together

## REMOVED Requirements

### Requirement: REQ-DGUI-17

The Library view MUST render the saved entries in two sections: Pinned and Library. The Pinned section MUST render every matching pinned entry in full; only the Library section MUST be paginated. Both sections MUST use one shared ordering.

#### Scenario: superseded by REQ-DGUI-25

- **WHEN** the Library page renders
- **THEN** pinned and non-pinned titles share one grid and one pagination

