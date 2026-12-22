# search-ux Specification

## Requirements


### Requirement: REQ-DGUI-UI-003

Client-side AbortController timeout (10s) for plugin search/fetch; displays error if timeout; add Cancel button; does not block UI navigation; falls back gracefully when fetch succeeds under timeout

#### Scenario: Fetch succeeds under 10s

- **WHEN** daemon responds within 10 seconds
- **THEN** Normal results displayed, no error shown

#### Scenario: Fetch exceeds 10s

- **WHEN** daemon takes >10 seconds to respond
- **THEN** Error message 'Timeout — server terlalu lama merespons' displayed; user can retry