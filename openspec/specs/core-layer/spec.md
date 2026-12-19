# core-layer Specification

## Requirements


### Requirement: REQ-CORE-1

The core library MUST compile without the crow HTTP layer; a core translation unit that includes crow breaks the cppisekai_core target.

#### Scenario: core target builds without crow

- **WHEN** `xmake build cppisekai_core` runs after the moves
- **THEN** it succeeds with no crow include on any core TU

### Requirement: REQ-CORE-2

Transport-independent logic MUST live in src/core or src/enrich_core; src/http MUST be the only place that registers crow routes and parses crow requests.

#### Scenario: http is a thin adapter

- **WHEN** a route TU is inspected after the change
- **THEN** it contains CROW_ROUTE registrations and crow request parsing, and delegates the body to a core function returning ApiOut

### Requirement: REQ-CORE-3

Moving code between layers MUST NOT change observable behavior: same route paths, same response bodies and status codes.

#### Scenario: existing tests stay green

- **WHEN** `xmake test` runs after the moves
- **THEN** every pre-existing test target passes unchanged in what it asserts