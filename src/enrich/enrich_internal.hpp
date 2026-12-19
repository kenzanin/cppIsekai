#pragma once

/** \file enrich_internal.hpp
 *  \brief Declarations for the enrichment helpers; definitions live in
 *  enrich_source.cpp / enrich_core (the crow-free half). Not public API. */

#include "http/api_ctx.hpp"
#include "enrich_legacy.hpp"

#include <algorithm>
#include <string>
#include <unordered_set>
#include <vector>

#include "plugin/plugin.hpp"
#include "store/store.hpp"

#include <glaze/glaze.hpp>

#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>

namespace http::api {

// -- enrich_source.cc --------------------------------------------------------
// GET /api/enrichment/<id>/<detail|covers>?plugin=&slug=&force=0|1
// cached-or-fetch / force per source. Never writes saved_manga / api_cache.
crow::response enrichment_source_response(plugin::Host& plugins, BS::thread_pool<>& db,
                                          BS::thread_pool<>& plugin_pool, Store& store, const std::string& id,
                                          const std::string& kind, const std::string& plugin,
                                          const std::string& slug, bool force);

} // namespace http::api
