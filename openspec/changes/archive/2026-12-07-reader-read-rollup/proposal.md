# reader-read-rollup

## Why

A title read entirely in the reader never showed as Done. `saved_manga.read_ch`
was rolled up in exactly two places: the detail-open path (`apply_read_rollup`
in `src/titlestate.hpp`) and the bulk `/chapter/flags` route. Reading chapters
in the reader flips `chapters.flags` bit0 through
`Store::chapter_read_max_bump` (last page turned == read), but that function
only wrote the chapter row. So a title read cover-to-cover kept `read_ch` at
whatever the last detail open computed, and the DONE badge (bit1 of
`status_flags`, composed from `read_ch >= total_ch`) stayed dark until the user
happened to open the detail page.

Observed live: `bbato/hell-mode-...` had all 149 chapter rows flagged read and
`read_ch = 149`, but the library grid had shown `145 / 149` and no DONE chip
before a detail open; a second row (`batcave/8413-arthur-sex.html`) had 5/5
rows read while the stored row still said `read_ch = 4`.

## What changes

`Store::chapter_read_max_bump` recomputes the saved-row rollup when it flips a
chapter's read bit: it counts the pair's flagged chapter rows, writes
`total_ch` through `saved_stats_update`, and writes `read_ch` through
`saved_read_rollup` (which composes bit1 = Done). The rollup runs only on the
bit0 flip, so a page turn inside an unfinished chapter costs nothing.

## Impact

- `src/store/store_chapters_flags.cpp` (one guarded block after the row update).
- `tests/test_store.cpp`: a reader-only Done case and a mid-chapter no-write case.
- No route, wire-format, or schema change; the reader/position and
  `/chapter/<id>/read` paths both go through the bumped function.
- The detail-open rollup stays as the repair path for rows written before this
  change.