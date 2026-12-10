## ADDED Requirements

### Requirement: REQ-IMG-10

The sliding prefetch window MUST treat one chapter number as one chapter: once a number has contributed pages (or when it is the position chapter), any later release carrying the same number MUST be skipped, so the budget reaches the next distinct number. Releases are still independently readable and exportable; only the prefetch walk dedupes.

#### Scenario: Duplicate release does not eat the window

- **WHEN** ch5 exists as releases A and B and the position is release A's last page
- **THEN** the window starts at chapter 6 and never contains release B's pages

#### Scenario: Distinct numbers are unaffected

- **WHEN** every chapter number is unique
- **THEN** the window walks the same chapters as before, in ascending order

#### Scenario: Sibling of the position chapter is skipped even when the anchor is exhausted

- **WHEN** the position chapter has no pages after the current page and a second release of that number follows it
- **THEN** the window continues at the next number, not at the sibling release

