## ADDED Requirements

### Requirement: REQ-HTTP-SERVER-1

The daemon serves requests with a worker pool large enough that one slow plugin-backed request does not stall every other endpoint.

#### Scenario: slow plugin call keeps other endpoints alive

- **WHEN** a plugin call blocks on an upstream timeout
- **THEN** /health and other requests are still answered by free workers

