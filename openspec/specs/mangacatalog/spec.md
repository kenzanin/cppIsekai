# mangacatalog Specification

## Requirements


### Requirement: REQ-MANGACATALOG-1

The chapters method MUST derive number, title and release_at from the row text for the table generation.

#### Scenario: table rows from ww7

- **WHEN** GET /plugin/readopm/chapters?id=one-punch-man on the real table markup
- **THEN** number=245, title='One Punch Man Chapter 245', release_at='2026-12-03'

#### Scenario: no row text

- **WHEN** a table site has no matching tbody > tr text
- **THEN** the previous href/label fallback still runs

### Requirement: REQ-MANGACATALOG-2

A generic anchor label MUST NOT become the chapter title when the row carries a numbered label.

#### Scenario: anchor label

- **WHEN** the anchor text is 'Read'
- **THEN** the title is still 'One Punch Man Chapter 245' from the row, not 'Read'

### Requirement: REQ-MANGACATALOG-3

The behaviour MUST be covered by a hermetic plugin test.

#### Scenario: regression harness

- **WHEN** test_plugin runs with the embedded mangacatalog table fixture
- **THEN** xmake test passes