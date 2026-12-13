## ADDED Requirements

### Requirement: REQ-DGUI-46

The dgui Plugins table MUST offer a per-plugin Clean action that clears only that plugin's cached API envelopes.

#### Scenario: clean one plugin

- **WHEN** the operator presses Clean on the xcomic row
- **THEN** dgui POSTs {"plugin":"xcomic"} to /plugins/cache-clear and reports the cleared key

#### Scenario: clean fails

- **WHEN** the daemon answers non-2xx
- **THEN** dgui reports the HTTP status instead of claiming success

