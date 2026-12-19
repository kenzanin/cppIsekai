## ADDED Requirements

### Requirement: REQ-cache-layout-13

Cache::img_ensure serializes remote page-image fetches per URL host: concurrent misses on one host take a per-host gate so at most one upstream fetch per host is in flight at a time; cache hits and distinct hosts are unaffected.

#### Scenario: misses to one host serialize

- **WHEN** two img_ensure misses for URLs on the same host run concurrently
- **THEN** the second img_ensure call returns only after the first fetch_() completes; their fetch_() sections do not overlap

#### Scenario: distinct hosts stay parallel

- **WHEN** two img_ensure misses target different URL hosts
- **THEN** both fetch_() calls may run concurrently (no shared gate)

#### Scenario: hits never gate

- **WHEN** img_ensure is called for a URL already cached
- **THEN** img_ensure returns without touching the gate

#### Scenario: gate is invisible to results

- **WHEN** a serialized fetch fails (403)
- **THEN** each returns the stored path it would have produced ungated; failure of one does not fail the other

