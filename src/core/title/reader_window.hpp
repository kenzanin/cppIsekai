#pragma once

/** \file reader_window.hpp
 *  \brief Reader window composition: chapter list + pages through the cached
 *  ABI path, skip flags from the store, math in reader::window_parts.
 *  Transport-independent -- the route only nudges the prefetch worker with
 *  the result. */

#include "core/envelope.hpp"
#include "core/pool.hpp"
#include "core/stale.hpp"

#include "core/plugin/plugin.hpp"
#include "core/reader/window.hpp"
#include "core/store/store.hpp"

#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>

#include <string>
#include <utility>
#include <vector>

namespace core::title {

/** \brief One title's reader window around \p pos. Empty result on any
 *  plugin failure -- the reader merely loses its prefetch. */
inline std::vector<reader::WindowPart> reader_window(Store& store, BS::thread_pool<>& db,
                                                    BS::thread_pool<>& plugin_pool, plugin::Host& plugins,
                                                    const std::string& plugin_id, const std::string& manga_id,
                                                    const reader::Position& pos) {
    // pages-local-first D4: the reader window is composed from the stored rows --
    // chapters and page lists are permanent once a title has been opened, so a
    // prefetch on a stored title costs no metadata request. The cached-or-live
    // envelope stays the path for a title with no rows at all (first open).
    std::vector<reader::Chapter> chapters;
    reader::Skipped skip;
    on_pool(db, [&] {
        for (const auto& s : store.chapters_list(plugin_id, manga_id)) {
            chapters.push_back(reader::Chapter{.id = s.chapter_id, .number = s.number});
        }
        // chapter-store 3.4: skip lives in the chapters.flags bitfield now
        // (bit1); the legacy host/skip keys ride in via chapters_upsert (D2).
        for (const auto& [ch_id, flags] : store.chapter_flags_list(plugin_id, manga_id)) {
            skip[ch_id] = (static_cast<unsigned>(flags) &
                           static_cast<unsigned>(std::to_underlying(ChapterFlag::kSkip))) != 0;
        }
        return 0; // on_pool is value-based
    });

    const auto id_params = [](const std::string& id) {
        glz::generic p;
        auto& o = p.data.emplace<glz::generic::object_t>();
        o["id"].data = id;
        return glz::write_json(p).value_or(std::string{});
    };

    if (chapters.empty()) { // never opened: cached-or-live, same seam as before
        const std::string chapters_query = id_params(manga_id);
        const std::string envelope = on_pool(plugin_pool, [&] {
            return call_cached(store, plugin_id, "chapters", chapters_query,
                               [&] { return plugins.call(plugin_id, "chapters", chapters_query); }, &plugins);
        });
        if (const auto data = envelope_data(envelope)) {
            for (const auto& item : *data) {
                if (!item.is_object()) {
                    continue;
                }
                const auto& entry = item.get_object();
                const auto* const id = entry.find("id");
                const auto* id_s = id == entry.end() ? nullptr : std::get_if<std::string>(&id->second.data);
                if (id_s == nullptr) {
                    continue;
                }
                double number = 0; // fractional chapter numbers are a thing
                if (const auto* const num = entry.find("number"); num != entry.end()) {
                    if (const auto* d = std::get_if<double>(&num->second.data)) {
                        number = *d;
                    }
                }
                chapters.push_back(reader::Chapter{.id = *id_s, .number = number});
            }
        }
    }
    if (chapters.empty()) {
        spdlog::warn("reader: no chapters for plugin='{}' manga='{}'", plugin_id, manga_id);
        return {};
    }

    const auto pages_of = [&](const std::string& chapter_id) {
        // D4: stored page rows first -- a page list the reader already resolved
        // needs no plugin call for prefetch either.
        auto stored = on_pool(db, [&] { return store.chapter_pages_urls(plugin_id, manga_id, chapter_id); });
        if (!stored.empty()) {
            return stored;
        }
        const std::string pages_query = id_params(chapter_id);
        const std::string env = on_pool(plugin_pool, [&] {
            return call_cached(store, plugin_id, "pages", pages_query,
                               [&] { return plugins.call(plugin_id, "pages", pages_query); }, &plugins);
        });
        std::vector<std::string> urls;
        if (const auto data = envelope_data(env)) {
            for (const auto& el : *data) {
                if (const auto* s = std::get_if<std::string>(&el.data)) {
                    urls.emplace_back(*s);
                }
            }
        }
        return urls;
    };

    const std::vector<reader::WindowPart> window = reader::window_parts(chapters, pages_of, pos, skip);
    std::size_t n = 0;
    for (const auto& part : window) {
        n += part.urls.size();
    }
    spdlog::info("reader window {} p{} -> {} page(s) in {} part(s)", pos.chapter_id, pos.page, n, window.size());
    return window;
}

} // namespace core::title
