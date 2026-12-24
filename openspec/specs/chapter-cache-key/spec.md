# chapter-cache-key Specification

## Requirements


### Requirement: REQ-CACHE-KEY-1

Chapter cache directories SHALL use a filesystem-safe suffix derived from the last 8 characters of the chapter id; path separators become underscores and trailing separators are dropped.

#### Scenario: slash in chapter id

- **WHEN** chapter id ends /v02/c013.3
- **THEN** page_rel writes ch013-2_c013.3/p001.webp as a direct child of the manga cache dir

### Requirement: REQ-CACHE-KEY-2

POST /chapter/state SHALL find cached chapter directories by their sanitized id suffix and report the direct page-file count; chapter_cached SHALL use the exact suffix when a chapter id is supplied.

#### Scenario: fractional fanfox chapter

- **WHEN** chapter id ends /v02/c013.3 and 16 page files exist in ch013-2_c013.3
- **THEN** cached is 16 and CBZ readiness is true

### Requirement: REQ-CACHE-KEY-3

Cache boot SHALL flatten legacy nested chapter directories and merge ch000-<suffix> duplicates into the highest nonzero chNNN-<suffix> directory with the same suffix.

#### Scenario: legacy nested layout

- **WHEN** ch013-2/c013.3/p001.webp exists on boot
- **THEN** the file moves to ch013-2_c013.3/p001.webp and the nested dir is removed

### Requirement: REQ-CACHE-KEY-4

The image cache route SHALL parse fractional ch query values by their integer prefix, and per-chapter CBZ export SHALL use the exact chapter cache directory derived from the chapter id.

#### Scenario: fractional reader image

- **WHEN** GET /cache/img receives ch=13.3
- **THEN** the cache context uses chapter 13 and the chapter id suffix