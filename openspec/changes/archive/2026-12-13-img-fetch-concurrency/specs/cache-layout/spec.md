## MODIFIED Requirements

### Requirement: REQ-cache-layout-14

The remote page-image fetch gate is a per-(host, plugin) counting semaphore sized by the plugin manifest `image_concurrency` (default 1, clamped 1..8); covers and cache hits bypass the gate.

#### Scenario: per-plugin limit gates concurrent fetches

- **WHEN** more than image_concurrency page-image misses for the same host are in flight for one plugin
- **THEN** at most image_concurrency fetch_() calls for that host run at once; excess callers wait until a permit frees

#### Scenario: default stays serial

- **WHEN** manifest omits image_concurrency
- **THEN** at most one in-flight fetch per host per plugin — identical to the REQ-cache-layout-13 behavior

#### Scenario: clamped to a sane range

- **WHEN** manifest sets image_concurrency outside 1..8
- **THEN** the limit is clamped to 1..8

#### Scenario: per-plugin independence

- **WHEN** two plugins fetch from the same URL host
- **THEN** each plugin gates its own fetches with its own limit under that shared host

