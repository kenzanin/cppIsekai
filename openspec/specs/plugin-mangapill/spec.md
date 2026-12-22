# plugin-mangapill Specification

## Requirements


### Requirement: REQ-DGUI-UI-002

Mangapill title strips ' - Mangapill' suffix from <title> tag; if suffix present, removed; if not present, title unchanged; verified via Lua gsub test

#### Scenario: Title with Mangapill suffix

- **WHEN** title contains ' - Mangapill'
- **THEN** Displays without ' - Mangapill' portion

#### Scenario: Title without suffix

- **WHEN** title does not contain ' - Mangapill'
- **THEN** Displays original title unchanged