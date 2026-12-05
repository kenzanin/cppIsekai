# Design

## D1: mirror the Web groups, not the Web DOM

The desktop reader keeps Dear ImGui widgets; only the grouping, ordering and
semantics of the Web top/bottom bars are copied (mode | zoom | direction on the
left, page label + chapter dropdown + back on the right). ImGui has no
`backdrop-blur` or tap-floating chrome; the toolbar stays docked at the top of
the reader panel and the page bar at the bottom.

## D2: modes limited to what the renderer can draw

`paged` and `spread` are selectable because both are a single texture (or a
two-page texture pair) drawn in the canvas. `webtoon` needs continuous
vertical rendering with lazy image streaming; it stays out of this change and
the select simply omits it rather than offering a mode that renders nothing.

## D3: no new storage for reader preferences

`/api/position/<plugin>/<slug>` already returns `mode`, `direction`, and
`zoom`, and `POST /reader/position` already accepts them. The desktop reader
restores them on open and writes them back with the position save it already
performs, so parity costs zero new endpoints and zero new files.

## D4: the chapter dropdown reads the chapters list, not prev/next

`/api/pages` answers only `prev_ch`/`next_ch`, which cannot populate a
dropdown. The reader therefore fetches `/api/chapters/<plugin>/<slug>` once per
manga (the Detail view already parses this envelope; the same fields
`id`/`number`/`title` drive the dropdown) and reuses it across chapter
switches inside that manga.

## D5: pointer thirds instead of ImGui buttons only

The Web reader pages by tapping the left third (or right third when RTL) and
toggles chrome with the centre third. The desktop reader applies the same
geometry to the image canvas, so clicking the page edge pages instead of doing
nothing, while the existing Prev/Next buttons keep working.

## D6: the indicator pill is not a live region

The Web pill is `aria-hidden` in effect (decorative, `pointer-events-none`).
The desktop equivalent is a non-interactive drawn pill in the bottom centre,
shown only while the chrome is hidden; it never steals focus or input.