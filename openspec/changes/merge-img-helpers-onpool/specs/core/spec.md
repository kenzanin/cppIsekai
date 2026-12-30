## ADDED Requirements

### Requirement: shared-img-fetch-helpers
Image URL host parsing and challenge-HTML detection MUST have a single core implementation reused by cache and HTTP fetcher.

#### Scenario: no behavior change
- **WHEN** image fetch/cache code evaluates host/challenge
- **THEN** behavior matches previous duplicated logic

### Requirement: single-on-pool
Pool hop helper MUST not be duplicated across core and transport layers.

#### Scenario: routes compile
- **WHEN** HTTP routes schedule work on pools
- **THEN** they use the core on_pool implementation
