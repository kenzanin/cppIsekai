## Why

The desktop Detail view exposed one button per chapter action (Read / Mark Read / Unread / Skip / Unskip) plus two competing read entry points (Read Latest and Continue Ch. N). The chapter table mixed status text with page counters, and only the whole-series CBZ export existed. This change makes the row a read shortcut, turns state actions into toggle icons, separates status from page numbers, adds a per-chapter CBZ export, and merges the two read buttons into one that reflects whether reading has started.

## What Changes

- Primary action: one button, `Start Read (Ch. N)` when no saved position maps to a loaded chapter, `Continue Read (Ch. N)` when it does; the separate `Continue Ch. N` button is removed.
- Chapter number and title cells become the read shortcut (click opens the reader); the `Read` action button is removed.
- Read and Skip become label-less toggle checkboxes with hover tooltips; `action_pending` disables them per row.
- Columns: `Status` (Read / Unread / Skipped) is separate from `Pages` (`read/total`) and `Cached` (files on disk).
- Per-chapter CBZ export reuses `GET /export/cbz` with the `<slug>/<chNNN>` sub-slug (same contract as the Web button), gated on a fully cached chapter, written to `<slug>-<chNNN>.cbz`.