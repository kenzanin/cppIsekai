#pragma once

/** \file title_data.hpp
 *  \brief The detail/related/chapters data path: row-first serve, stale layer,
 *  chosen overlay, read rollup and write-through -- pure composition of core
 *  calls. The route TU only registers the crow routes and maps ApiOut. */

#include "core/api.hpp"
#include "core/envelope.hpp"
#include "core/pool.hpp"
#include "core/stale.hpp"
#include "core/title/title_state.hpp"

#include "core/enrich_core/enrich.hpp"

#include "core/plugin/plugin.hpp"
#include "core/store/store.hpp"

#include <glaze/glaze.hpp>

#include <ctime>
#include <string>

namespace core::title {

/** \brief The shared body of the detail/chapters endpoints: disabled = cache-only via the
 *  stale layer, json envelope. `method` is the plugin method; the title key is the slug.
 *
 *  manga-detail-table: a saved row with materialized detail answers /api/detail
 *  from the row (D3) -- no plugin call, `cached` flagged (D8), enrichment overlay
 *  intact (D7). Otherwise the live path runs and the resolved fields are written
 *  back through materialize_detail (D2, route-level -- never inside apply_chosen). */
inline core::ApiOut title_data(plugin::Host& plugins, BS::thread_pool<>& db, BS::thread_pool<>& plugin_pool,
                              Store& store, const std::string& plugin, const std::string& slug,
                              const std::string& method) {
    if (!valid_title_pair(plugin, slug)) {
        return {.status = 404, .body = R"({"ok":false,"error":"unknown title"})"};
    }
    glz::generic p;
    auto& po = p.data.emplace<glz::generic::object_t>();
    po["id"].data = slug; // the slug IS the title key the cache layout and plugins mint
    const std::string params = glz::write_json(p).value_or(std::string{});

    std::string body = method == "detail" ? enrich::saved_detail_response(store, db, plugin, slug)
                                          : std::string{}; // '' unless the row serves
    if (method == "chapters") {
        // library-promote-on-save D3: stored rows answer first; '' = cold, the
        // cached-or-live path below runs and materializes on the way out.
        body = chapters_row_response(store, db, plugin, slug);
    }
    const bool row_served = !body.empty();
    if (!row_served) {
        body = on_pool(plugin_pool, [&] {
            return call_cached(store, plugin, method, params, [&] { return plugins.call(plugin, method, params); },
                               &plugins);
        });
    }
    if (method == "detail") { // chosen rides BOTH paths: newer picker edits must win over the row
        body = enrich::apply_chosen(store, db, plugin, slug, body);
    }
    if (method == "detail") {
        // library-grid-stats: the read rollup is pure-DB compute -- run it on
        // both paths so a cached (row-served) open keeps read_ch/Done fresh.
        const std::string chs_body = on_pool(db, [&] {
            if (auto row = store.api_cache_get(plugin, stale_key(plugin, "chapters", params))) {
                return row->payload;
            }
            return std::string{};
        });
        if (!row_served) {
            enrich::materialize_detail(store, db, plugin, slug, body); // write-through (D2, post-merge)
            // library-grid-stats 2.2: saved-manga stat sync on detail open.
            // Reuse the stale-served envelopes already in api_cache (no extra
            // network); failures leave the last-known stats untouched. A row-
            // served answer learned nothing new -- the sync would only feed the
            // display synopsis back into the source column (D4), so it skips.
            sync_saved_stats(store, db, plugin, slug, body, chs_body);
        } else {
            apply_read_rollup(store, db, plugin, slug, chs_body); // row-serve: stats only
        }
        // library-grid-stats: detail open is the writer of status_flags (via the
        // rollup above); echo the stored bitfield back so the page badges read
        // exactly what the library grid renders.
        const int flags = on_pool(db, [&] {
            const auto row = store.saved_get(plugin, slug);
            return row ? row->status_flags : 0;
        });
        // host owns the status vocabulary: every plugin's raw site text lands
        // here once, so no plugin re-derives the five canonical strings.
        body = detail::normalize_status_field(body);
        body = detail::inject_status_flags(body, flags);
    }
    if (method == "chapters") {
        // chapter-store 2.1: every chapters parse materializes identity rows
        // (the UI's canonical list path; flags/legacy-inherit ride inside).
        materialize_chapters(store, db, plugin, slug, body);
    }
    return {.status = 200, .body = std::move(body)};
}

} // namespace core::title
