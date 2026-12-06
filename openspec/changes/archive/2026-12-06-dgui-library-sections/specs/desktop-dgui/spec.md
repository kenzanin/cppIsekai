## ADDED Requirements

### Requirement: REQ-DGUI-17

The Library view MUST render the saved entries in two sections: Pinned and Library. The Pinned section MUST render every matching pinned entry in full; only the Library section MUST be paginated. Both sections MUST use one shared ordering.

#### Scenario: pinned entries are never paged

- **WHEN** 41 pinned entries and 300 library entries match the filter
- **THEN** the Pinned section shows all 41 and the pagination bar only counts the 300 library entries

#### Scenario: no pinned entries

- **WHEN** no saved entry has the pinned bit
- **THEN** the Pinned heading is not drawn and the Library section starts at the top of the grid

### Requirement: REQ-DGUI-18

The Library toolbar MUST expose the Web grid controls: a text search over title and plugin, an all-plugins selector, seven 3-state badge filters (New, Done, Ongoing, Hiatus, Canceled, Completed, Dup) cycling off -> show -> hide -> off, a sort key selector (added, title, progress, recent read, recent update, dup), a direction toggle, and a Reset action. Any change to the search text, plugin, badge, sort, or direction MUST reset the page to 1.

#### Scenario: badge cycles three states

- **WHEN** the user clicks Done twice
- **THEN** the filter goes show then hide, and a third click returns it to off

#### Scenario: filter change resets pagination

- **WHEN** the user is on page 3 and clicks the New badge
- **THEN** the view shows page 1 of the filtered list

#### Scenario: reset restores web defaults

- **WHEN** the user clicks Reset after filtering
- **THEN** search, plugin, badges, and direction clear and the sort returns to recent read descending

### Requirement: REQ-DGUI-19

The Library section MUST be paginated at columns x 5 entries per page, MUST show a Prev / Next control and a Page N / M label when there is more than one page, and MUST clamp the current page when filtering shrinks the result set.

#### Scenario: page size follows the column count

- **WHEN** the grid lays out 5 columns
- **THEN** one page holds 25 library entries

#### Scenario: clamp after filtering

- **WHEN** the user is on page 4 and a filter leaves 31 entries (2 pages)
- **THEN** the view shows page 2 and the label reads Page 2 / 2

#### Scenario: single page hides the pager

- **WHEN** the filtered Library section has 12 entries
- **THEN** no Prev/Next control is drawn

### Requirement: REQ-DGUI-20

GET /api/library MUST include the row's dup_group so the desktop grid can offer the Dup badge and the Dup sort key.

#### Scenario: duplicate row

- **WHEN** a saved row has dup_group 4
- **THEN** the JSON row carries dup_group 4 and the Dup badge shows it

