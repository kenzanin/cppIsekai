# Design

## Context
`home_context()` (`src/transport/http/http_pages_context.cpp`) calls `store.saved_list()` (`get_all`, no limit), reads `title_meta_get_many` for all rows, hands all cover URLs to `covers.nudge()`, and builds a `saved_list` context array carrying `name`, `syn`, `alt` and all stat fields. `grid_body.mustache` renders every row into `<li data-*>` and Alpine's `gridPage` does `filter`/`sort`/`slice(perPage)` in JS. `GET /api/library` (`http_api_library_read.cpp`) also returns the full list; `detail.js:loadLibrary()` fetches it just to find one `(plugin, slug)` pair.

`test_gridjs.cpp` executes the `gridPage` script in QuickJS against a DOM shim and asserts client-side filter/sort behavior; `test_templates.cpp` golden-locks the rendered `grid_body.mustache` output.

## Goals / Non-Goals
**Goals:** bounded HTML/JSON payload independent of shelf size (O(perPage) cards), one authoritative filter/sort/pagination implementation, preserve every existing grid control, shareable URL state and SSR first paint (no FOUC).

**Non-Goals:** SQL query rewrite or new indexes (one in-memory pass over `saved_list()` is sufficient for thousands of rows); FTS5 search beyond the existing `q` substring over name/alt/synopsis; changing `/api/library`'s full-array contract; cover-image lazy loading semantics on cards.

## Decisions
- **D1 — Core `GridQuery` + pure view functions.** `src/core/library/grid_query.hpp` owns `GridQuery` (plain string fields, no Crow types) and parses a key/value map; `src/core/library/grid_view.hpp` owns `filter_sort_page(saved, query, upstream_fn) -> GridPage{items, total, page, per_page, pages}` and `shelf_stats(saved) -> ShelfStats`. HTTP adapters only translate `crow::request::url_params` into the flat map and serialize the result. Core has zero transport/UI dependencies.
- **D2 — Exact semantics parity.** `q` is a case-insensitive substring over `name + alt_titles + synopsis_display|synopsis` (alt JSON array joined with spaces); `plugin`, `pin`, `dup`, `f=<kind>:show|hide|off` with 3-state chips (`new`=bit0, `done`=bit1, `ongoing`=bit2, `hiatus`=bit3, `canceled`=bit4, `completed`=bit5, `orphan`=upstream state). `show` means "only matching", `hide` means "exclude matching". Sort keys `added|title|progress|read|update|dup` + `dir=asc|desc`, default `read` desc with `added` desc tiebreak; `title` uses case-insensitive name compare with `added` desc tiebreak; `progress` = `read_ch / total_ch` (0 when total 0); `dup` groups non-zero `dup_group` contiguously then sorts by name. `perPage` sent by client as `cols * 5` (10/20/30), clamped server-side to 1..60 with default 30. `page` is 1-based and clamped to `[1, pages]`. `covers.nudge()` receives only the current page's covers, and `title_meta_get_many()` only the current page's keys.
- **D3 — SSR page-only + shared card partial.** Extract the `<li>` card block from `grid_body.mustache` into `grid_cards.mustache`; `grid_body.mustache` includes `{{>grid_cards.mustache}}` for the initial SSR page from `home_context()`. Sidebar plugin counts, `stat_*`, `dup_total`, `pinned_total`, `saved_total_all`, `has_dup`, `has_stats` and `has_orphan` are computed from the full shelf in the same DB read and stay SSR; this also fixes the current gap where SSR cards had no `data-state` and `hasOrphan()` could never be true on first paint.
- **D4 — HTML partial endpoint over JSON card rendering.** `GET /library/grid/cards?<query>` renders `grid_cards.mustache` with only `items` + `dimmed`/`cover_q`/`plugin_name` and sets `X-Grid-Total`, `X-Grid-Pages`, `X-Grid-Page`, `X-Grid-Per-Page`. Reusing Mustache for both SSR and subsequent pages keeps one card markup source and preserves SSR `cover-dim` / `pinned` classes (no client-paint FOUC). Alpine `gridPage` keeps its `q`/`plugin`/`sort`/`sortDir`/`dup`/`pinOnly`/`filterState`/`page`/`perPage` state, `localStorage` prefs and `history.replaceState` URL sync, but replaces in-DOM filtering with `apply()` -> `htmx.ajax('GET', '/library/grid/cards?' + qs, {target:'#saved-cards', swap:'innerHTML'})`, guarded by a query-signature check to avoid request loops. `htmx:afterRequest` for this path reads the headers and calls `rescan()`, `save()`, `sync()`. `q` input is debounced (~120 ms). `grid:reset`, `grid:plugin`, `grid:toggle-dup`, `grid:toggle-pin` events and all existing control labels/aria attributes stay intact.
- **D5 — Detail membership endpoint.** `GET /api/library/membership?plugin=&slug=` returns `{ok:true, saved:<bool>, pinned:<bool>}`; `detail.js:loadLibrary()` uses it instead of `/api/library`. `/api/library` keeps its full-array response unchanged for other callers.
- **D6 — URL compatibility.** All existing query keys (`q`, `plugin`, `sort`, `dir`, `dup`, `pin`, `f`, `page`) keep their meaning, so saved links and `?page=` deep links continue to work; SSR clamps an out-of-range `page`.

## Risks / Trade-offs
- Filter/sort/page changes now cost one localhost HTTP request; debouncing `q` avoids a burst per keystroke.
- `htmx.ajax` + Alpine `afterSwap` interplay must not recurse: `apply()` fetches only on signature change, and the response handler sets `last_sig` before `rescan()`.
- `test_gridjs.cpp` currently asserts DOM filtering; it must be rewritten for the server-driven controller (shim gains `htmx.ajax` + header-bearing `afterRequest`).
- Golden fixtures for `grid_body.mustache` change; re-lock with the two-step `CPPISEKAI_UPDATE_GOLDEN=1` then `CPPISEKAI_UPDATE_GOLDEN_ACK=1` flow.

## Questions and answers
- Q: Keep client-side filtering as a fallback for small libraries? A: No — two implementations would drift; server is authoritative for all sizes.
- Q: Should `/api/library` also become paginated? A: No, not in this change; the detail page stops calling it via `/api/library/membership`, and its array contract stays stable for external callers.
- Q: Does the first paint still render cards without JS? A: Yes, SSR renders the requested page from `home_context()`.
