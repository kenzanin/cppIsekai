## Why

DGUI's Cached column never advanced for the chapter the prefetch worker was filling. Reading the last page of chapter N spills the window into N+1, the worker writes those images to disk, but `POST /chapter/state` only emitted `cached` inside an `if (total > 0)` branch. `total` comes from the stored page rows, and rows are minted only when a chapter is actually opened -- the reader-window path resolves N+1's page URLs in memory without persisting them. So a prefetched chapter reported nothing and the row rendered `-` until the user opened it.

## What Changes

- `/chapter/state` reports `cached` from the chapter's cache directory whenever that directory exists, independently of `total`.
- `total` keeps its current rule: absent until the chapter's page list is stored.
- A chapter with a known total but a cleared directory still reads `cached: 0`, never `-` (unchanged).

## Impact

- Affected specs: chapter-list-controls
- Affected code: `src/http/http_api_state_state.cpp` (emission rule), new header-only `src/http/state_fields.hpp`, `tests/test_state_fields.cpp`