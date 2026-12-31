#include "http_pages_context.hpp"
#include <glaze/glaze.hpp>
#include "core/enrich/enrich_internal.hpp"
#include "http_routes.hpp"

#include "core/plugin/url_codec.hpp"

#include <optional>
#include <utility>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

namespace http {

// library-migrate: normalized title key (alnum, lowercased) for the exact-match
// badge; the corpus is the stored name + every alt title, precomputed here.
std::string title_key(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalnum(u) != 0) {
            out += static_cast<char>(std::tolower(u));
        }
    }
    return out;
}

crow::json::wvalue layout(Store& /*store*/, BS::thread_pool<>& /*db*/, const char* active) {
    crow::json::wvalue ctx;
    ctx["active_" + std::string(active)] = true;
    return ctx;
}

core::library::GridQuery request_grid_query(const crow::request& req) {
    std::map<std::string, std::string> p;
    for (const auto& k : req.url_params.keys()) {
        p[k] = req.url_params.get(k);
    }
    return core::library::parse_grid_query(p);
}

crow::json::wvalue grid_cards_context(Store& store, BS::thread_pool<>& db,
                                      const std::vector<SavedManga>& saved,
                                      const std::unordered_set<std::string>& registered,
                                      const std::map<std::string, std::string>& plugin_names,
                                      const core::library::GridQuery& query,
                                      reader::CoverWorker& covers,
                                      core::library::GridPage* out_page) {
    const auto page = core::library::filter_sort_page(saved, query, registered);
    if (out_page != nullptr) {
        *out_page = page;
    }
    // overlay chosen enrichment covers/titles on the page rows only: ONE batched
    // title_meta read instead of 2N mutexed per-title queries over the whole shelf.
    std::vector<std::pair<std::string, std::string>> tm_keys;
    tm_keys.reserve(page.items.size());
    for (const auto* m : page.items) {
        tm_keys.emplace_back(m->plugin, m->slug);
    }
    const auto tm = on_pool(db, [&] { return store.title_meta_get_many(tm_keys); });
    const auto chosen_field = [](const glz::generic& chosen, const char* key) -> std::optional<std::string> {
        if (!chosen.is_object()) {
            return std::nullopt;
        }
        const auto& cd = chosen.get_object();
        const auto it = cd.find(key);
        if (it == cd.end()) {
            return std::nullopt;
        }
        if (const auto* s = std::get_if<std::string>(&it->second.data); s != nullptr && !s->empty()) {
            return *s;
        }
        return std::nullopt;
    };
    std::vector<std::optional<std::string>> ovl(page.items.size());
    std::vector<std::optional<std::string>> ovl_title(page.items.size());
    for (std::size_t i = 0; i < page.items.size(); ++i) {
        const auto it = tm.find({page.items[i]->plugin, page.items[i]->slug});
        if (it == tm.end()) {
            continue;
        }
        glz::generic chosen;
        if (glz::read_json(chosen, it->second.chosen) != glz::error_code::none) {
            continue;
        }
        ovl[i] = chosen_field(chosen, "cover");
        ovl_title[i] = chosen_field(chosen, "title");
    }
    std::vector<reader::CoverJob> jobs;
    for (std::size_t i = 0; i < page.items.size(); ++i) {
        const std::string c = ovl[i].value_or(page.items[i]->cover);
        if (!c.empty()) {
            jobs.push_back({.url = c, .plugin = page.items[i]->plugin});
        }
    }
    if (!jobs.empty()) {
        covers.nudge(std::move(jobs));
    }

    crow::json::wvalue ctx;
    ctx["saved_mode"] = !saved.empty();
    ctx["empty_saved"] = saved.empty();
    std::vector<crow::json::wvalue> saved_rows;
    saved_rows.reserve(page.items.size());
    for (std::size_t i = 0; i < page.items.size(); ++i) {
        const auto& m = *page.items[i];
        crow::json::wvalue row;
        row["name"] = ovl_title[i].value_or(m.name);
        row["slug"] = m.slug;
        row["plugin"] = m.plugin;
        const auto pn = plugin_names.find(m.plugin);
        row["plugin_name"] = pn != plugin_names.end() && !pn->second.empty() ? pn->second : m.plugin;
        row["cover"] = ovl[i].value_or(m.cover);
        // grid cover src is built SERVER-side (/cache/img?url={{cover_q}}), so the url
        // must arrive fully percent-encoded: its own `?token=..&ttl=..` would otherwise
        // be cut at the first `&` by the route's raw_url parse and the truncated fetch
        // returns an HTML error page that gets stored as the "cover".
        row["cover_q"] = plugin::url_encode(ovl[i].value_or(m.cover));
        row["url"] = std::string("/view/manga/") + m.plugin + "/" + m.slug;
        row["status"] = m.status;
        row["total_ch"] = m.total_ch;
        row["read_ch"] = m.read_ch;
        row["status_flags"] = m.status_flags;
        // library-pin: a bool, not 0/1 -- crow's mustache treats ANY number as truthy.
        row["pinned"] = m.pinned != 0;
        row["dimmed"] = (static_cast<unsigned>(m.status_flags) &
                          static_cast<unsigned>(std::to_underlying(StatusFlag::kDim))) != 0;
        row["last_read_at"] = static_cast<double>(m.last_read_at);
        row["added_at"] = static_cast<double>(m.added_at);
        row["dup"] = m.dup_group;
        row["updated_at"] = static_cast<double>(m.updated_at);
        row["syn"] = !m.synopsis_display.empty() ? m.synopsis_display : m.synopsis;
        row["alt"] = m.alt_titles;
        row["state"] = registered.find(m.plugin) == registered.end() ? "orphan" : "live";
        saved_rows.push_back(std::move(row));
    }
    ctx["saved_list"] = std::move(saved_rows);
    ctx["grid_total"] = page.total;
    ctx["grid_page"] = page.page;
    ctx["grid_pages"] = page.pages;
    ctx["grid_per_page"] = page.per_page;
    return ctx;
}

crow::json::wvalue home_context(Store& store, BS::thread_pool<>& db, const crow::request& req,
                                reader::CoverWorker& covers) {
    const auto query = request_grid_query(req);
    const auto plugins = on_pool(db, [&] { return store.plugins(); });
    std::unordered_set<std::string> registered;
    std::map<std::string, std::string> plugin_names;
    for (const auto& p : plugins) {
        registered.insert(p.plugin_id);
        plugin_names[p.plugin_id] = p.name;
    }

    auto ctx = layout(store, db, "library");
    ctx["q"] = query.q;
    ctx["plugin"] = query.plugin;
    ctx["filtered"] = !query.plugin.empty();

    // Sidebar counts, stat cards and chip visibility come from ONE full-shelf read;
    // only `grid_cards_context` ships rows, and only for the requested page.
    const auto saved = on_pool(db, [&] { return store.saved_list(); });
    const auto stats = core::library::shelf_stats(saved, registered);
    const auto count_for = [&](const std::string& id) {
        const auto it = stats.saved_by_plugin.find(id);
        return it == stats.saved_by_plugin.end() ? 0 : it->second;
    };

    std::vector<std::pair<int, crow::json::wvalue>> counted_rows;
    counted_rows.reserve(plugins.size());
    for (const auto& item : plugins) {
        // plugin-lifecycle: disabled stays listed in the library sidebar —
        // only the search picker drops it (search_script.mustache p.enabled).
        crow::json::wvalue row;
        row["name"] = item.name;
        row["id"] = item.plugin_id;
        row["titles"] = std::to_string(count_for(item.plugin_id));
        row["current"] = item.plugin_id == query.plugin;
        if (!item.plugin_id.empty()) {
            row["logo"] = item.plugin_id;
        }
        counted_rows.emplace_back(count_for(item.plugin_id), std::move(row));
    }
    std::ranges::stable_sort(counted_rows, [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<crow::json::wvalue> plugin_rows;
    plugin_rows.reserve(counted_rows.size());
    for (auto& p : counted_rows) {
        plugin_rows.push_back(std::move(p.second));
    }
    ctx["plugins"] = std::move(plugin_rows);

    ctx["stat_read"] = stats.stat_read;
    ctx["stat_unread"] = stats.total - stats.stat_read;
    ctx["stat_done"] = stats.stat_done;
    ctx["stat_new"] = stats.stat_new;
    ctx["stat_ongoing"] = stats.stat_ongoing;
    ctx["stat_complete"] = stats.stat_complete;
    ctx["stat_unknown"] = stats.stat_unknown;
    ctx["dup_total"] = std::to_string(stats.dup_total);
    ctx["pinned_total"] = std::to_string(stats.pinned_total);
    ctx["saved_total"] = std::to_string(stats.total);
    ctx["saved_total_all"] = std::to_string(stats.total);
    ctx["has_dup"] = stats.has_dup;
    ctx["has_stats"] = stats.has_stats;
    ctx["has_orphan"] = stats.has_orphan;

    core::library::GridPage page;
    auto cards = grid_cards_context(store, db, saved, registered, plugin_names, query, covers, &page);
    ctx["saved_mode"] = std::move(cards["saved_mode"]);
    ctx["empty_saved"] = std::move(cards["empty_saved"]);
    ctx["saved_list"] = std::move(cards["saved_list"]);
    ctx["grid_total"] = page.total;
    ctx["grid_page"] = page.page;
    ctx["grid_pages"] = page.pages;
    ctx["grid_per_page"] = page.per_page;

    spdlog::info("library plugin='{}' q='{}' page {}/{} -> {} cards of {} saved", query.plugin, query.q,
                 page.page, page.pages, page.items.size(), stats.total);
    return ctx;
}

crow::response html(const std::string& file, const crow::json::wvalue& ctx) {
    crow::response r{crow::mustache::load(file).render(ctx)};
    // HTML shell references static-content snapshots the build can change; let the
    // browser revalidate instead of pinning a stale broken shell (see reader topbar).
    r.set_header("Cache-Control", "no-cache");
    return r;
}

} // namespace http
