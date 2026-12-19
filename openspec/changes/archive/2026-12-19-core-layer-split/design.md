## Layers
- core: store, cache, fetch, plugin, browser, config, update, log sinks, title-state, enrich core, assets map. No crow.
- transport: src/http (crow routes, response shaping, stale-serve wrap, crow log handler, mustache loader install).
- ui: src/dgui, src/dgui2 (talk HTTP to the daemon; already independent).

## Decisions
- D1 on_pool moves to src/core/pool.hpp (it is a pool hop, not HTTP). http_routes.hpp re-includes it so existing call sites keep compiling.
- D2 api_cache helpers move to src/core/envelope.hpp; http/stale.hpp includes it and keeps only the crow-side wrap (call_cached).
- D3 titlestate.hpp becomes src/core/title/title_state.hpp inside namespace core::title, with valid_title_pair moving next to it. refresh_title no longer reaches into http.
- D4 enrich splits: the crow-free functions move to src/enrich_core/ under namespace core::enrich; src/enrich keeps enrichment_source_response and re-exports the moved names into http::api so route call sites are unchanged. normalize_chosen takes glz::generic instead of crow::json::rvalue.
- D5 assets::init stops installing the mustache loader; http calls assets::install_mustache_loader() at serve().
- D6 log: CrowSpdlogHandler/crow_log_level move to src/http/crow_log.hpp.
- D7 xmake: target cppisekai_core (static) compiles the crow-free modules; the daemon links it. A core source that includes crow breaks the core build, which is the gate.

## Verification
xmake build cppisekai_core, xmake -y, xmake test, grep crow over src/core returns nothing.