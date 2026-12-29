#pragma once

/** \file http_routes.hpp
 *  \brief Internal route-registration seams (design D3, change source-split-clangdoc).
 *
 * serve() stays the composition root: it builds the app, the prefetch worker
 * and then delegates to the two registration seams below. Helpers the seams
 * share live here as inline glue; page/api-private helpers stay in their
 * translation units.
 *
 * Pool hopping is core (core/pool.hpp), re-exported here as http::on_pool so
 * route code keeps one spelling.
 */

#include "parse_num.hpp"

#include "core/pool.hpp"

#include <crow.h>
#include <BS_thread_pool.hpp>

#include <spdlog/spdlog.h>

#include <cstdlib>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <utility>

#include "core/cache/cache.hpp"
#include "core/config/config.hpp"
#include "core/log/log.hpp"
#include "core/plugin/plugin.hpp"
#include "core/reader/cover_worker.hpp"
#include "core/reader/worker.hpp"
#include "core/store/store.hpp"

namespace http {

/** \brief Pool hop (core/pool.hpp), same call shape every route already uses. */
template <class Fn> auto on_pool(BS::thread_pool<>& pool, Fn fn) -> decltype(fn()) {
    return core::on_pool(pool, std::move(fn));
}

/** \brief Query parameter or empty string. */
inline std::string param(const crow::request& req, const char* key) {
    const char* value = req.url_params.get(key);
    return (value != nullptr) ? value : "";
}

/** \brief 1-based page number from a query value. */
inline int page_of(const std::string& text) {
    const int page = parse::to_int(text, 1);
    return page < 1 ? 1 : page;
}

/** \brief HTML pages + the log websocket: /, /library/grid, /search,
 *  /plugins, /about, /logs, ws /log. */
void register_pages(crow::SimpleApp& app, Store& store, BS::thread_pool<>& db, LogBuffer& logs,
                    reader::CoverWorker& covers);

/** \brief JSON API: plugin registry/call routes, reader position/skip,
 *  config save, image cache, CBZ export, dev reload. */
void register_api(crow::SimpleApp& app, Store& store, BS::thread_pool<>& db, BS::thread_pool<>& plugin_pool,
                  plugin::Host& plugins, cache::Cache& images, reader::Worker& prefetch, reader::CoverWorker& covers,
                  const std::string& ini_path, const config::Overrides& overrides);

} // namespace http

namespace http {
void register_static(crow::SimpleApp& /*app*/);
} // namespace http
