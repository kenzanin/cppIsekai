# Tasks

- [x] 1.1 Move on_pool to src/core/pool.hpp and re-include it from http_routes.hpp
- [x] 1.2 Move kApiCacheTtl/envelope_ok/envelope_data/stale_key to src/core/envelope.hpp; stale.hpp includes it
- [x] 1.3 Move titlestate.hpp to src/core/title/title_state.hpp (namespace core::title) with valid_title_pair
- [x] 1.4 Point update/scheduler at core/title/title_state.hpp so it includes no http header
- [x] 1.5 Move crow-free enrich functions to src/enrich_core/ under namespace core::enrich
- [x] 1.6 Re-export the moved enrich names into http::api so route call sites stay unchanged
- [x] 1.7 Take glz::generic in normalize_chosen instead of crow::json::rvalue
- [x] 1.8 Move CrowSpdlogHandler/crow_log_level to src/http/crow_log.hpp
- [x] 1.9 Move the mustache loader install out of assets::init into http serve()
- [x] 1.10 Add the cppisekai_core xmake target without crow
- [x] 1.11 Build cppisekai_core, the daemon and the full test suite green
