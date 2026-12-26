## ADDED Requirements

### Requirement: REQ-CH-SORT-2

Library and detail chapter lists honor plugin sort order; no host-side re-sort that can flip 6-1/6-2.

#### Scenario: detail chapter list order

- **WHEN** GET /api/chapters/<plugin>/<slug> after upsert with sort_key
- **THEN** response chapter order matches plugin sort_key order

#### Scenario: backward compatibility

- **WHEN** existing DB rows have empty sort_key
- **THEN** ordering falls back to number + chapter_id (no regression)

