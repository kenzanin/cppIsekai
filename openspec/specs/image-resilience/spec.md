# image-resilience Specification

## Requirements


### Requirement: REQ-IMAGE-RESILIENCE-1

Page-image fetches MUST use a bounded short transport timeout so a tarpitting host cannot freeze the reader for the global 30s fetch timeout.

#### Scenario: dead mirror returns no bytes

- **WHEN** a /cache/img page fetch is sent to a host that accepts but never answers
- **THEN** the fetch returns no image within the short image timeout.

### Requirement: REQ-IMAGE-RESILIENCE-2

The plain retry MUST run only when the first attempt produced a response; a transport error MUST fail once without a second wait.

#### Scenario: timeout is not doubled

- **WHEN** the emulated image fetch ends with a transport error
- **THEN** no second fetch is issued and the image request returns 404 immediately.

### Requirement: REQ-IMAGE-RESILIENCE-3

When a plugin detects a dead image source and has no fallback, its pages method MUST return an empty list rather than URLs it knows are unfetchable.

#### Scenario: godacomic dead mirror without comick chapters

- **WHEN** the mirror probe fails and no comick chapter mapping exists
- **THEN** pages returns ok with an empty data array and the reader shows 'No pages.'