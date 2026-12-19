# core Specification

## Requirements


### Requirement: REQ-CORE-1

The core layer SHALL compile and link without the crow HTTP library, so it can be embedded as a library by another application.

#### Scenario: core target builds without crow

- **WHEN** xmake build cppisekai_core runs
- **THEN** the target compiles and links without any crow package

#### Scenario: no crow include in core

- **WHEN** src/core is searched for crow
- **THEN** no include or symbol of crow appears

### Requirement: REQ-CORE-2

Pool hopping, api_cache envelope helpers and title-state domain logic SHALL live in the core layer, not in src/http.

#### Scenario: on_pool is core

- **WHEN** a core TU needs a pool hop
- **THEN** it includes core/pool.hpp, not http/http_routes.hpp

#### Scenario: title-state is core

- **WHEN** update/scheduler calls refresh_title
- **THEN** it includes core/title/title_state.hpp and no http header

#### Scenario: envelope helpers are core

- **WHEN** a consumer parses an ABI envelope
- **THEN** envelope_data, stale_key and kApiCacheTtl come from core/envelope.hpp

### Requirement: REQ-CORE-3

Enrichment core logic SHALL be free of crow types: response shaping stays in the transport layer.

#### Scenario: chosen normalization is transport-free

- **WHEN** normalize_chosen parses a chosen object
- **THEN** it takes glz::generic and returns a JSON string, no crow type

#### Scenario: route keeps its response

- **WHEN** GET /api/enrichment/<id>/detail runs
- **THEN** the crow response is built by the route wrapper in src/http and the core returns domain data

### Requirement: REQ-CORE-4

The transport layer SHALL own HTTP-specific adapters: the crow log handler and the mustache asset loader.

#### Scenario: log sinks stay core

- **WHEN** log.hpp is included by a core TU
- **THEN** it pulls no crow header

#### Scenario: asset map stays core

- **WHEN** assets::init loads a zip
- **THEN** it fills the in-memory map only and http installs the mustache loader at serve()