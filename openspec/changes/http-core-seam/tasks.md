# Tasks

- [ ] 1.1 core: ApiOut + ok/err envelope helpers (core/api.hpp) and the single crow mapping point
- [ ] 1.2 core: move stale-serve layer to core/stale.hpp and update http includes
- [ ] 1.3 test: point test_stale at the moved stale header
- [ ] 1.4 core: move pages composition (pages_api, pages_source) to core/pages on glaze
- [ ] 1.5 test: point test_pages at the moved pages headers
- [ ] 1.6 core: move img helper out of http/ with include updates
- [ ] 1.7 core: move cbz export helper out of http/ with include updates
- [ ] 1.8 core: move position helper out of http/ with include updates
- [ ] 1.9 core: move state_fields helper out of http/ with include updates
- [ ] 1.10 core: move content helpers out of http/ with include updates
- [ ] 1.11 core: move title data path to core/title/title_data; route TU keeps CROW_ROUTE only
- [ ] 1.12 core: move enrichment source path to enrich_core returning ApiOut
- [ ] 1.13 core: shrink src/enrich to crow glue (or remove it when empty)
- [ ] 1.14 core: move reader window composition to core/title/reader_window
- [ ] 1.15 gate: cppisekai_core builds without crow
- [ ] 1.16 gate: xmake -y is zero-warning
- [ ] 1.17 gate: xmake test is green
