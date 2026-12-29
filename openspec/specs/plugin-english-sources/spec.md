# plugin-english-sources Specification

## Requirements


### Requirement: REQ-PES-1

The five new English sources are available as Lua plugins with search/detail/chapters/pages where the upstream site exposes them.

#### Scenario: search returns normalized items

- **WHEN** search is called with a title query
- **THEN** items carry id, name and cover in the host ABI

#### Scenario: chapters return distinct numbers

- **WHEN** chapters is called for a known series
- **THEN** chapter numbers reflect the upstream chapter number, not an index or volume