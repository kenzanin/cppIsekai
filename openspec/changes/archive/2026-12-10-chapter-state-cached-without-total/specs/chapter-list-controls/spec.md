## ADDED Requirements

### Requirement: REQ-CLC-13

`POST /chapter/state` SHALL report a chapter's `cached` page count from its cache directory whenever that directory holds files, independently of whether the chapter's `total` page count is known. `total` SHALL stay absent until the chapter's page list is stored. A chapter whose `total` is known but whose directory was cleared SHALL report `cached: 0`, never an absent field.

#### Scenario: Prefetched chapter reports its count

- **WHEN** the prefetch worker filled chapter N+1's directory while the reader is still in chapter N, and that chapter was never opened (no stored page rows)
- **THEN** `POST /chapter/state` returns `cached` for that chapter with no `total`, and the detail row shows the count instead of `-`

#### Scenario: Cleared chapter still reads zero

- **WHEN** a chapter has a stored page count and its cache directory was cleared
- **THEN** the response carries `total` and `cached: 0`

