# performance Specification

## Requirements


### Requirement: REQ-PERFORMANCE-1

The daemon MUST bound on-disk log growth by rotating the log file when it exceeds a configured size while preserving the active log path.

#### Scenario: log rotation at threshold

- **WHEN** the active log reaches the configured maximum size
- **THEN** it is rotated and logging continues in a fresh file

#### Scenario: rotation disabled

- **WHEN** rotation is disabled or size is zero
- **THEN** existing single-file behavior is preserved

### Requirement: REQ-PERFORMANCE-2

Batch chapter/page persistence MUST execute in one transaction and SQLite MUST use WAL with a busy timeout so concurrent readers do not block writers.

#### Scenario: page replace atomic

- **WHEN** chapter pages are replaced
- **THEN** delete and insert commit together in one transaction

#### Scenario: busy timeout configured

- **WHEN** the store opens the database
- **THEN** WAL, synchronous=NORMAL, and busy_timeout are applied

### Requirement: REQ-PERFORMANCE-3

Grid and detail cover images MUST request cached derivatives where available and libvips memory usage MUST be bounded, while reader pages remain full-resolution.

#### Scenario: cover derivative served

- **WHEN** a grid or detail cover is requested and a derivative exists
- **THEN** the smaller cached derivative is served

#### Scenario: reader page untouched

- **WHEN** a reader page is requested
- **THEN** the original full-resolution image is served

### Requirement: REQ-PERFORMANCE-4

Web UI cover images MUST use lazy loading and asynchronous decoding without changing existing filtering, sorting, or empty-state behavior.

#### Scenario: lazy cover markup

- **WHEN** the library or search grid is rendered
- **THEN** cover images carry loading=lazy and decoding=async

#### Scenario: existing controls unchanged

- **WHEN** pinned, duplicate, or sort controls are used
- **THEN** their toggle and ordering semantics remain unchanged

### Requirement: REQ-PERFORMANCE-5

Cache misses for the same plugin request MUST be deduplicated in-flight, and boot-time cache scanning MUST not block serving the first request.

#### Scenario: concurrent cache miss

- **WHEN** two identical plugin calls miss the cache at the same time
- **THEN** only one upstream fetch runs and both callers receive the result

#### Scenario: startup scan backgrounded

- **WHEN** the daemon boots with a large image cache
- **THEN** health and page routes respond while the scan finishes