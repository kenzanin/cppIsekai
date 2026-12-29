#pragma once

/** \file enrich.hpp
 *  \brief Crow-free enrichment core: stored-source lookup, chosen-field
 *  normalization and the title_meta overlay. Transport shapes its response. */

#include "core/pool.hpp"

#include "core/store/store.hpp"

#include <glaze/glaze.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace core::enrich {

/** \brief The per-source entry of the stored `fetched` array, as a JSON
 *  object ready to be served; nullopt when this source has nothing stored.
 *  `out_fetched_at` receives the entry's fetched_at. */
std::optional<std::string> stored_source(const std::string& fetched_json, const std::string& id,
                                         const std::string& kind, std::int64_t& out_fetched_at);

/** \brief Validate + normalize the POST chosen member into a compact JSON
 *  string. nullopt on any shape violation (caller returns 400). Exact key
 *  whitelist; artist/author accept String or List<String> and normalize to
 *  array. */
std::optional<std::string> normalize_chosen(const glz::generic& ch);

/** \brief Read a field from an already-parsed chosen object (batch callers
 *  avoid a second title_meta_get per field). */
std::optional<std::string> chosen_field(const glz::generic& chosen, const char* key);

/** \brief Chosen display title from title_meta.chosen; nullopt when
 *  unset/empty. */
std::optional<std::string> chosen_title(Store& store, BS::thread_pool<>& db, const std::string& plugin,
                                       const std::string& slug);

/** \brief Chosen cover override from title_meta.chosen; nullopt when
 *  unset/empty. */
std::optional<std::string> chosen_cover(Store& store, BS::thread_pool<>& db, const std::string& plugin,
                                       const std::string& slug);

/** \brief Merge title_meta.chosen over the scraper detail envelope (design
 *  D3): chosen.<field> ?? source; tags = (source tags + chosen.tags_add) -
 *  chosen.tags_hidden; cover override also exposed as `chosen_cover`;
 *  `enrichment: {fetched_at, chosen}` rides the top level for the Alpine
 *  picker. Corrupt/absent rows return the envelope untouched. */
std::string apply_chosen(Store& store, BS::thread_pool<>& db, const std::string& plugin, const std::string& slug,
                         const std::string& envelope);

/** \brief D2: persist the resolved display fields of a detail envelope onto
 *  the saved row. Called from /api/detail after apply_chosen and from
 *  refresh_title when the detail method ran -- NEVER from apply_chosen
 *  itself (the enrichment guard test asserts candidates never touch
 *  saved_manga). */
void materialize_detail(Store& store, BS::thread_pool<>& db, const std::string& plugin, const std::string& slug,
                        const std::string& resolved_env);

/** \brief D3/D7/D8: the row-served detail envelope for a saved manga -- row
 *  values plus the title_meta overlay (enrichment block + chosen_cover),
 *  flagged cached. Empty string when the row cannot serve. */
std::string saved_detail_response(Store& store, BS::thread_pool<>& db, const std::string& plugin,
                                  const std::string& slug);

/** \brief library-promote-on-save D2: promote the pair's cached
 *  detail/chapters envelopes onto local rows -- zero plugin calls. Silent
 *  no-op when nothing is cached. */
void promote_saved_cached(Store& store, BS::thread_pool<>& db, const std::string& plugin, const std::string& slug);

} // namespace core::enrich
