## ADDED Requirements

### Requirement: REQ-DGUI-39

The Plugins view SHALL provide a text filter that fuzzy-matches plugin name and key case-insensitively as a subsequence, ranks matching rows by match tightness, and hides non-matching rows.

#### Scenario: fuzzy filter ranks and hides

- **WHEN** the user types e.g. mgafire into the plugins filter box
- **THEN** rows whose name or key fuzzy-match are shown ranked by match tightness (substring before wider spread), non-matching rows are hidden, and an empty box shows every row

