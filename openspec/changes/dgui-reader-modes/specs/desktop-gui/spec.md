## ADDED Requirements

### Requirement: REQ-DGUI-13

The desktop reader MUST offer the four reading modes of the Web reader - webtoon, paged, spread-h and spread-v - and MUST persist the chosen mode through the same /reader/position payload the Web reader writes, using the tokens `webtoon`, `paged`, `spread-h` and `spread-v`. Spread-h MUST draw two pages side by side (mirrored under rtl), spread-v MUST draw two pages stacked, and webtoon MUST draw one page per row as a continuously scrollable vertical strip.

#### Scenario: Webtoon is scrollable

- **WHEN** the user picks webtoon
- **THEN** pages render one per row in a vertical strip that the wheel scrolls and the position save follows the topmost visible page

#### Scenario: Spread-h pairs pages

- **WHEN** the user picks spread-h on a chapter with more than one page
- **THEN** two pages render side by side per screen and the page label reads p 1-2 / N

#### Scenario: Spread-v pairs pages

- **WHEN** the user picks spread-v
- **THEN** two pages render stacked per screen and paging advances by two

#### Scenario: Mode round-trips through position

- **WHEN** the desktop reader saves spread-v and the same title is opened in the Web reader
- **THEN** the Web reader opens in spread-v

### Requirement: REQ-DGUI-14

The desktop reader MUST announce the end of a chapter: on the last page of a chapter it MUST draw an end-of-chapter hint, and stepping forward from there MUST move to the next chapter when one exists or, on the last chapter, show an end-of-title notice offering a way back to Detail.

#### Scenario: Last page hints the end

- **WHEN** the user opens the last page of a chapter with a next chapter
- **THEN** an end-of-chapter hint is drawn and Next Chapter is available

#### Scenario: Last chapter ends the title

- **WHEN** the user steps past the last page of the last chapter
- **THEN** an end-of-title notice appears with a Back to Detail action

### Requirement: REQ-DGUI-15

The desktop reader MUST treat the stored page as the first page of the visible view in every mode, so resuming a spread reopens the pair that contains the stored page and resuming webtoon starts at the stored row.

#### Scenario: Resume inside a pair

- **WHEN** a title was saved on page 4 in spread-h
- **THEN** reopening it shows the pair starting at page 4 and the label reads p 4-5

