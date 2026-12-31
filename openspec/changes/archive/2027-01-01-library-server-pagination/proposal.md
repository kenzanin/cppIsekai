# library-server-pagination

## Why
The Library grid sends every saved row to the browser on `/` and `/library/grid`, and `/api/library` returns every row on every detail open. `store.saved_list()` has no `LIMIT`, `home_context()` renders all rows into `#saved-cards` with `syn`/`alt` data attributes, and Alpine `gridPage` filters, sorts and paginates in the DOM. With 500+ titles the HTML payload, DOM node count and `covers.nudge` prefetch set all grow linearly, even though only 10–30 cards are visible.

The earlier `library-grid-controls` decision chose client-side pagination because the saved set was small enough; the library has outgrown that assumption.

## What Changes
- Server-authoritative Library query: `q`, `plugin`, `pin`, `dup`, 3-state status/orphan filters, `sort`, `dir`, `page`, `perPage` parsed once into a core `GridQuery` and applied by pure core functions over one `saved_list()` read.
- SSR renders only the requested page of cards; sidebar counts, stat cards and chip visibility come from one full-shelf aggregate pass. Cover prefetch is limited to the visible page.
- New `GET /library/grid/cards?<query>` HTML partial endpoint (same card markup via a shared Mustache partial) driven by `htmx.ajax`, with `X-Grid-Total`/`X-Grid-Pages`/`X-Grid-Page`/`X-Grid-Per-Page` headers. Alpine `gridPage` becomes a state + URL + prefs controller, no longer a DOM filter/sorter.
- New `GET /api/library/membership?plugin=&slug=` for the detail page's saved/pinned toggle, replacing its full `/api/library` fetch.

## Scope
- Core: `src/core/library/grid_query.hpp`, `src/core/library/grid_view.hpp` (new, header-only, no transport/UI deps).
- HTTP: `src/transport/http/http_pages_context.{hpp,cpp}`, `src/transport/http/http_pages_library.cpp`, `src/transport/http/http_api_library_read.cpp`.
- Templates/JS: `src/ui/web/templates/grid_cards.mustache` (new partial), `src/ui/web/templates/grid_body.mustache`, `src/ui/web/static/detail.js`, `src/ui/web/static/app.js` if shared htmx wiring is needed.
- Tests: `tests/test_library_grid.cpp` (new target), `tests/test_gridjs.cpp`, `tests/test_templates.cpp` + golden fixtures.
