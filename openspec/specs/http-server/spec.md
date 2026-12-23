# http-server Specification

## Requirements


### Requirement: REQ-SBH-1

The daemon SHALL bind to the address in [server] bind, default 127.0.0.1.

#### Scenario: default bind

- **WHEN** no bind is configured
- **THEN** the listener is bound to 127.0.0.1 only

#### Scenario: explicit bind

- **WHEN** CPPISEKAI_BIND=0.0.0.0
- **THEN** the listener binds all interfaces

### Requirement: REQ-HTTP-SERVER-1

The daemon serves requests with a worker pool large enough that one slow plugin-backed request does not stall every other endpoint.

#### Scenario: slow plugin call keeps other endpoints alive

- **WHEN** a plugin call blocks on an upstream timeout
- **THEN** /health and other requests are still answered by free workers