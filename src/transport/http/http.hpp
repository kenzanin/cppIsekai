#pragma once

/** \file http.hpp
 *  \brief HTTP layer surface: the single cache fetcher and serve(). */

#include "core/cache/cache.hpp"
#include "core/config/config.hpp"
#include "core/log/log.hpp"
#include "core/plugin/plugin.hpp"
#include "core/store/store.hpp"

#include <BS_thread_pool.hpp>
#include <functional>
#include <string>

/** \brief Production fetcher for cache misses: one curl GET, body on 2xx,
 *  else nullopt. Single choke point by design -- proxy (ini [server] proxy)
 *  rides on every handle via the fetch gate (src/fetch); keep it that way.
 *  plugin (when non-empty) attaches that plugin's image Referer -- manifest
 *  `image_referer` override, else the origin of `website`. */
cache::Fetcher makeCurlFetcher(const std::string& proxy, const plugin::Host& plugins);
cache::ImgFetcher makeRichCurlFetcher(const std::string& proxy, const plugin::Host& plugins);

/** \brief Composition root: registers every route on a fresh crow app and
 *  blocks in run() until shutdown. */
void serve(Store& store, BS::thread_pool<>& db, BS::thread_pool<>& plugin_pool, plugin::Host& plugins, LogBuffer& logs,
           cache::Cache& images, const std::string& bind, int port, const std::string& ini_path, const config::Overrides& overrides,
           const std::string& templates_dir);
