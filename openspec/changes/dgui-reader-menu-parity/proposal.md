# dgui-reader-menu-parity

## Why

The desktop reader (`src/dgui/view_reader.cpp`) grew its own toolbar: Prev/Next
Chapter, a Fit button, zoom `-/100%/+`, Prev Page / slider / Next Page. The Web
reader (`templates/reader_top.mustache`, `reader_bottom.mustache`) offers a
different, richer surface: a reading-mode select, a zoom preset select
(fit W / fit H / 1:1 / custom), an LTR/RTL direction select, an `n / m` page
label, a chapter dropdown populated with every chapter, an exit-to-detail button,
and a bottom bar with the manga title plus a page grid (<=24 pages) or page
dropdown (>24). Keyboard and pointer navigation differ as well.

Two UIs for one daemon should page, zoom, and switch chapters the same way, so
this change aligns the desktop reader's menu and navigation with the Web reader.

## What Changes

- Top bar mirrors the Web groups in the same order: mode | zoom | direction,
  then page label, chapter dropdown, back-to-detail.
- Bottom bar mirrors the Web bar: manga title, page grid (<=24) or page dropdown.
- Pointer navigation mirrors the Web tap zones: left/right third of the image
  steps pages (direction-aware), the centre third toggles the chrome, and a
  pill indicator shows the page while the chrome is hidden.
- Keyboard map matches the Web reader key for key.
- Mode, direction, and zoom persist through the daemon's existing
  `/reader/position` record and are restored on the next open.

## Out of scope

Continuous webtoon rendering (the desktop reader shows one view at a time) and
the `Done` end-of-chapter overlay. Both are tracked separately; the Web reader
remains the reference implementation.