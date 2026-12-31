## 1. Core query/view
- [x] 1.1 Add header-only `src/core/library/grid_query.hpp` (GridQuery + flat-map parse, perPage/page clamp) and `src/core/library/grid_view.hpp` (`filter_sort_page`, `shelf_stats`) with exact semantics parity from D2
- [x] 1.2 Add `tests/test_library_grid.cpp` target covering q/alt/syn, 3-state chips, status_flags bits, orphan state, all sort keys + tiebreaks, perPage/page clamping and aggregates

## 2. Server routes and context
- [x] 2.1 Rework `home_context()` to compute full-shelf aggregates once, apply `GridQuery` for one page, batch `title_meta_get_many` and `covers.nudge` only for that page, and set `data-state` / `has_orphan`
- [x] 2.2 Extract card markup to `src/ui/web/templates/grid_cards.mustache`; add `GET /library/grid/cards` partial route with `X-Grid-*` headers
- [x] 2.3 Add `GET /api/library/membership?plugin=&slug=` and switch `detail.js:loadLibrary()` to it

## 3. Client
- [x] 3.1 Rewrite `gridPage` in `grid_body.mustache` as state/URL/prefs controller driving `htmx.ajax` with signature guard, debounced `q`, header-driven pager and preserved events/controls

## 4. Verify
- [x] 4.1 Re-lock `tests/test_templates.cpp` golden fixtures (two-step update) and rewrite `tests/test_gridjs.cpp` for the server-driven controller
- [x] 4.2 Run `xmake -y` and `xmake test` (zero warnings, all green)
- [x] 4.3 Live smoke with 500+ saved rows: verify `/` HTML card count bounded by perPage and filter/sort/page requests return correct slices
