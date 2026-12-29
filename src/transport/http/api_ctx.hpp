#pragma once

/** \file api_ctx.hpp
 *  \brief Internal shared context + helpers for the http_api route TUs.
 *  Monolith split (compile parallelism, <=~200 loc per unit): one Ctx of
 *  service refs handed to every register_*; state keys, body field readers
 *  and the title-pair guard live here once. Not a public http surface.
 */

#include "http_routes.hpp"
#include "core/stale.hpp"

#include "core/api.hpp"
#include "core/pool.hpp"
#include "core/title/reader_window.hpp"
#include "core/title/title_state.hpp"

#include "core/config/config.hpp"
#include "core/store/store.hpp"

#include "core/position_api.hpp"
#include "core/reader/window.hpp"

#include <cstdlib>
#include <ctime>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace http::api {

/** Service handles every route group needs; built once in register_api. */
struct Ctx {
    crow::SimpleApp& app;
    Store& store;
    BS::thread_pool<>& db;
    BS::thread_pool<>& plugin_pool;
    plugin::Host& plugins;
    cache::Cache& images;
    reader::Worker& prefetch;
    reader::CoverWorker& covers;
    const std::string& ini_path;
    const config::Overrides& overrides;
};

// Reserved plugin_state rows for host bookkeeping: the last reader position
// (the anchor the skip-rerun reads back) and per-pair detail flags.
inline constexpr const char* kStateHost = "host";

// Typed readers for request/state JSON: absent or wrong-typed -> default.
// House crow accessors throw on a type mismatch; bodies are a trust boundary.
inline std::string str_field(const crow::json::rvalue& j, const char* key) {
    return j.has(key) && j[key].t() == crow::json::type::String ? std::string(j[key].s()) : std::string{};
}
inline long num_field(const crow::json::rvalue& j, const char* key, long def) {
    return j.has(key) && j[key].t() == crow::json::type::Number ? j[key].i() : def;
}

// The reader window composition moved to core (core/title/reader_window.hpp);
// this alias keeps the route call sites unchanged.
using core::title::reader_window;

/** \brief Map a core ApiOut onto a crow JSON response -- the ONE place a core
 *  reply becomes an HTTP response. */
inline crow::response json_out(core::ApiOut out) {
    crow::response r{out.status, std::move(out.body)};
    r.set_header("Content-Type", "application/json");
    return r;
}

// Route-group registration, one TU each (http_api_*.cpp).
void register_admin(Ctx& /*c*/); // plugin registry/admin + config endpoints
void register_library(Ctx& /*c*/); // saved-library CRUD
void register_title(Ctx& /*c*/);   // detail/related/chapters/refresh envelopes
void register_reader(Ctx& /*c*/); // reader window + position routes
void register_state(Ctx& /*c*/); // chapter skip/read/state flags
void register_content(Ctx& /*c*/); // reader pages, image cache, cbz export
void register_enrich(Ctx& /*c*/); // enrichment fetch/chosen/reset

// Title-state domain moved to core (core/title/title_state.hpp); these names
// stay in http::api so existing route call sites do not churn.
namespace detail = core::title::detail;
using core::title::valid_title_pair;
using core::title::apply_read_rollup;
using core::title::chapters_row_response;
using core::title::materialize_chapters;
using core::title::sync_saved_stats;
using core::title::RefreshOutcome;
using core::title::RefreshResult;
using core::title::refresh_title;

} // namespace http::api
