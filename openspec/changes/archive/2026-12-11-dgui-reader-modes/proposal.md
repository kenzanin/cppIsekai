# Proposal

## Why

The desktop reader offers two modes where the reader-page spec defines four. `spread-h` and
`spread-v` are collapsed into one "Spread" entry that draws a single page, so neither works, and
`webtoon` is not offered at all even though the mode token round-trips through /api/position. A
title saved in webtoon on the Web therefore opens in a one-page "spread".

Reaching the last page of a chapter gives no feedback (the Web draws a "Done" overlay and offers the
next chapter), and the page bar cannot step past a chapter edge.

## What Changes

- Four reading modes with Web-parity tokens.
- Spread pairing anchored at the page that was open when spread was entered.
- Webtoon drawn as a continuously scrollable vertical strip.
- End-of-chapter hint, Next Chapter / Finish, and an end-of-title notice.
- Resume keeps the stored page as the first page of the visible view.

## Capabilities

### Modified Capabilities

- `desktop-gui`