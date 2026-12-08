# reader-read-rollup — design

## D1: roll up at the flip, not on every bump

`chapter_read_max_bump` runs on every reader page save. Recomputing the rollup
unconditionally would rewrite the saved row (a WAL frame) on every page turn of
every chapter. The bit0 flip is the only event that can change `read_ch`, so the
recompute is guarded by a local `just_read` flag set inside the existing
threshold check.

## D2: same composition as the detail path

The recompute reuses `saved_stats_update` + `saved_read_rollup` rather than
writing columns directly, so Done is composed by `compose_flags` exactly as the
detail open and `/chapter/flags` compose it. Total comes from the chapter row
count (not an envelope), which is the source of truth established for the
row-served detail path.

## D3: no new store API

Everything needed already exists; the fix is three statements in the one
function that owns the bit0 flip. A dedicated `saved_rollup_from_rows` helper
would have had exactly one caller.

## D4: the detail-open rollup stays

Rows written before this change may still be stale. `apply_read_rollup` on the
detail open remains the repair path, so opening a title fixes it too. The live
repair for this session was a `POST /chapter/flags {all:true,set:1}`, which
runs the same rollup.
