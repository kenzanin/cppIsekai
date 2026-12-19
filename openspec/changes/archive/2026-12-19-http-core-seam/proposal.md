## Why

The core/transport split landed layering, but the HTTP seam is still wide: `enrich/` includes `http/api_ctx.hpp`, `pages_api`/`pages_source` and several crow-free helpers still sit under `src/http/`, and `title_data_response` -- pure composition of core calls -- lives in the route TU. Each of those makes `cppisekai_core` incomplete and keeps transport headers in the core dependency graph.

## What Changes

Move the remaining transport-independent code out of `src/http/` into `src/core/` (and `src/enrich_core/`), and make the crow layer a thin adapter:

- a crow-free `ApiOut` response type so core functions return `{status, body}` instead of `crow::response`;
- stale-serve layer, pages composition, title data path and enrichment source path become core;
- the pure helper headers (`img.hpp`, `export_cbz.*`, `position_api.hpp`, `state_fields.hpp`, `http_content_internal.hpp`) move under `src/core/`;
- the reader-window composition moves to core as well;
- remaining in `http/`: `Ctx` (holds `crow::SimpleApp&`), route registration, request parsing, and the mustache page contexts.

## Impact

- `src/core/` gains `api.hpp`, `stale.hpp`, `pages/`, title data path, reader window, and the moved helpers.
- `src/enrich_core/` gains the enrichment source path; `src/enrich/` shrinks to crow glue.
- `src/http/*` route TUs become thin mappers; includes updated across http TUs and tests.
- `xmake.lua`: `cppisekai_core` file list grows; test targets that list the moved sources explicitly are updated.
- Behavior unchanged: same routes, same bodies, same status codes -- the existing tests are the regression gate.