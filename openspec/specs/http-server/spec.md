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