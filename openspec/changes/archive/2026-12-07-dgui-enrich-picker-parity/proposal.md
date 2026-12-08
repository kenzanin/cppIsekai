# dgui-enrich-picker-parity

## Why

The desktop Alt-detail picker did not match the Web detail wizard. The Web UI
loads the scraper's own detail as a `SRC` source, merges every source's
candidates, and renders each candidate as one selectable chip (alt titles,
each source's synopsis, one chip per author/artist/tag). The desktop picker
instead showed one row of per-source "Use all / Use title / Use synopsis /
Use authors / Use artists / Use tags" buttons: all candidates of a field
collapsed into one choice, the website's own values were never offered, and
there was no way to pick a single alt title or toggle one tag.

## What changes

- The picker loads `GET /plugin/<plugin>/detail?id=<slug>` as source `source`
  (`SRC`) before the enrichment sources, for both kinds.
- Alt-detail renders merged per-item chips: TITLE (main title + `alt_titles`,
  normalized dedupe, main titles first), one synopsis chip per distinct text,
  and one toggle chip per author / artist / tag, each tagged with its source
  badge (SRC / MD / MU).
- Selecting a selected chip drops that key from `chosen` (same as the Web
  wizard's undefined-patch), so a field can be restored without the Reset
  button.
- Applying a choice no longer closes the picker: per-chip toggling needs the
  window to stay open while the detail envelope reloads the highlights.
- Covers keep the per-source grids (each grid needs its own referer); the
  website's own cover is now listed as the SRC grid.

## Impact

- `src/dgui/view_detail.hpp`: `AltTitle`, `ChosenNow`, `parse_chosen`,
  `merged_titles`, `merged_names`, `merged_synopses`, `wizard_key`,
  `ChosenPatch::remove`, `EnrichCandidate::{cover, alt_titles}`.
- `src/dgui/view_detail.cpp`: SRC candidate load, merged chip picker, picker
  stays open after a save.
- `src/dgui/tests/test_dgui.cpp`: parser + merge + remove-patch tests.
- No daemon endpoint or plugin contract change.