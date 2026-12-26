# UPDATE Specification

## Requirements


### Requirement: REQ-UPDATE-1

Auto-update candidates never include pinned manga whose stored status is Complete (or a passthrough containing 'complete').

#### Scenario: completed title never candidate

- **WHEN** saved manga is pinned with status Completed
- **THEN** update_candidates returns rows without that slug