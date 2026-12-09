## ADDED Requirements

### Requirement: REQ-DGUI-36

The Library sidebar plugin navigator SHALL list plugins by owned title count, most titles first, and SHALL break ties on the plugin key so the order stays stable across refreshes.

#### Scenario: biggest library first

- **WHEN** two plugins own 2 and 1 titles and the 1-title plugin appears first in the payload
- **THEN** the 2-title plugin renders above it

#### Scenario: equal counts stay stable

- **WHEN** two plugins own the same number of titles
- **THEN** the plugin keys order them ascending, independent of payload order

