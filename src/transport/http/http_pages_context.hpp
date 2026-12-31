#pragma once

/** \file http_pages_context.hpp
 *  \brief Mustache context builders shared by the page routes. */

#include "core/library/grid_query.hpp"
#include "core/library/grid_view.hpp"
#include "http_routes.hpp"

#include <crow.h>

#include <map>
#include <string>
#include <unordered_set>
#include <vector>

namespace http {

std::string title_key(const std::string& value);
crow::json::wvalue layout(Store& store, BS::thread_pool<>& db, const char* active);

/** \brief Flattened Crow url_params -> core GridQuery. */
core::library::GridQuery request_grid_query(const crow::request& req);

/** \brief Build the `saved_list` context for one page from one full `saved_list()` read.
 *  Should not be called with an empty saved list. */
crow::json::wvalue grid_cards_context(Store& store, BS::thread_pool<>& db,
                                      const std::vector<SavedManga>& saved,
                                      const std::unordered_set<std::string>& registered,
                                      const std::map<std::string, std::string>& plugin_names,
                                      const core::library::GridQuery& query,
                                      reader::CoverWorker& covers,
                                      core::library::GridPage* out_page = nullptr);

crow::json::wvalue home_context(Store& store, BS::thread_pool<>& db, const crow::request& req,
                                reader::CoverWorker& covers);
crow::response html(const std::string& file, const crow::json::wvalue& ctx);

} // namespace http
