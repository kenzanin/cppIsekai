#include "core/plugin/url_codec.hpp"
#include "api_ctx.hpp"

#include "core/cache/slug.hpp"
#include "core/state_fields.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace http::api {

void register_state_state(Ctx& c) {
    auto& app = c.app;
    auto& store = c.store;
    auto& db = c.db;
    auto& images = c.images;

    // Batch read/skip state (chapter-list-controls 1.2): one round trip for
    // the detail page list. Absent keys omit the field.
    CROW_ROUTE(app, "/chapter/state").methods(crow::HTTPMethod::POST)([&](const crow::request& req) -> crow::response {
        const auto body = crow::json::load(req.body);
        std::vector<std::string> ids;
        std::string plugin;
        std::string slug;
        if (body && body.has("ids") && body["ids"].t() == crow::json::type::List) {
            for (const auto& v : body["ids"]) {
                if (v.t() == crow::json::type::String) {
                    ids.push_back(v.s());
                }
            }
        }
        if (body) {
            if (body.has("plugin") && body["plugin"].t() == crow::json::type::String) {
                plugin = body["plugin"].s();
            }
            if (body.has("slug") && body["slug"].t() == crow::json::type::String) {
                slug = body["slug"].s();
            }
        }
        // One walk of the v3 chapter tree: dir name -> file count. Duplicate
        // releases land in sibling dirs (chNNN vs chNNN-id8suffix);
        // number-only dirs can't be matched to an id, so only the
        // suffix-shaped dirs are reported here.
        std::map<std::string, int> cached_dirs;
        if (!plugin.empty() && !plugin.contains('/') && !slug.empty() && !slug.contains('/')) {
            const fs::path base = fs::path("data/cache") / "img" / images.ns(plugin) / "manga" / cache::slug_dir(slug);
            std::error_code ec;
            if (fs::is_directory(base, ec)) {
                for (const auto& e : fs::directory_iterator(base, ec)) {
                    if (ec) {
                        break;
                    }
                    if (!e.is_directory(ec)) {
                        continue;
                    }
                    const std::string dir = e.path().filename().string();
                    if (!dir.starts_with("ch")) {
                        continue;
                    }
                    int n = 0;
                    for (const auto& p : fs::directory_iterator(e.path(), ec)) {
                        if (!ec && p.is_regular_file(ec)) {
                            ++n;
                        }
                    }
                    if (n > 0) {
                        cached_dirs[dir] = n;
                    }
                }
            }
        }
        // Sanitized last-8 of the id == the cache-dir suffix (page_rel).
        // Match the suffix after chNNN- so ids without "-chapter-" (UUIDs,
        // fanfox .../v02/c013.3) still find their directory.
        const auto cached_for = [&cached_dirs](const std::string& id) -> std::optional<int> {
            const std::string expected = chapter_dir_suffix(id);
            for (const auto& [dir, n] : cached_dirs) {
                const auto dash = dir.find('-');
                if (dash == std::string::npos) {
                    if (expected.empty()) {
                        return n;
                    }
                    continue;
                }
                if (dir.substr(dash + 1) == expected) {
                    return n;
                }
            }
            return std::nullopt;
        };
        crow::json::wvalue out;
        out = crow::json::wvalue::object();
        on_pool(db, [&] {
            // chapter-store 3.2: skip/read DONE come from the flags bitfield,
            // progress from the master row, total from the pages table -- the
            // legacy host shadows are gone.
            const std::map<std::string, int> flags =
                plugin.empty() ? std::map<std::string, int>{} : store.chapter_flags_list(plugin, slug);
            const std::map<std::string, int> read_max =
                plugin.empty() ? std::map<std::string, int>{} : store.chapter_read_max_list(plugin, slug);
            for (const auto& id : ids) {
                if (const auto f = flags.find(id); f != flags.end()) {
                    if ((static_cast<unsigned>(f->second) &
                         static_cast<unsigned>(std::to_underlying(ChapterFlag::kSkip))) != 0) {
                        out[id]["skip"] = true;
                    }
                    if ((static_cast<unsigned>(f->second) &
                         static_cast<unsigned>(std::to_underlying(ChapterFlag::kRead))) != 0) {
                        out[id]["done"] = true;
                    }
                }
                if (const auto r = read_max.find(id); r != read_max.end() && r->second > 0) {
                    out[id]["read"] = r->second;
                }
                const int t = plugin.empty() ? 0 : store.chapter_pages_count(plugin, slug, id);
                // cached is a disk fact, total a store fact: a chapter the prefetch
                // worker filled but the reader never opened has files and no rows.
                const ChapterCacheFields fields = chapter_cache_fields(t, cached_for(id));
                if (fields.total) {
                    out[id]["total"] = *fields.total;
                }
                if (fields.cached) {
                    out[id]["cached"] = *fields.cached;
                }
            }
            return 0;
        });
        crow::response res{out};
        res.set_header("Content-Type", "application/json");
        return res;
    });
}

} // namespace http::api
