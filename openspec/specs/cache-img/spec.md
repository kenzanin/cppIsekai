# cache-img Specification

## Purpose

TBD - created by archiving change cache-img-error-reason. Update Purpose after archive.

## Requirements

### Requirement: cache-img-error-reason
`/cache/img` failures MUST include a machine-readable and copyable reason distinguishing app timeout/transport, upstream HTTP/challenge/non-image, plugin disabled, missing context, and store failures.

#### Scenario: timeout is reported
- **WHEN** image fetch fails due to transport timeout/error
- **THEN** response includes timeout reason and app timeout detail

#### Scenario: UI shows copyable reason
- **WHEN** a reader image fails to load
- **THEN** UI shows the error reason and provides a copy action
