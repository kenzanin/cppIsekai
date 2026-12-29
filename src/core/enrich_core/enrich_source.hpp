#pragma once

/** \file enrich_source.hpp
 *  \brief Enrichment source fetch: cached-or-fetch / force per source. Core
 *  half -- returns ApiOut, never writes saved_manga / api_cache. */

#include "core/api.hpp"
#include "core/pool.hpp"

#include "core/plugin/plugin.hpp"
#include "core/store/store.hpp"

#include <string>

namespace core::enrich {

/** \brief GET /api/enrichment/<id>/<detail|covers|recommendations>?plugin=&slug=&force=0|1
 *  shape. Best-first title retry when the library name finds nothing. */
core::ApiOut enrichment_source(plugin::Host& plugins, BS::thread_pool<>& db, BS::thread_pool<>& plugin_pool,
                               Store& store, const std::string& id, const std::string& kind,
                               const std::string& plugin, const std::string& slug, bool force);

} // namespace core::enrich
