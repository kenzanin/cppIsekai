#include "core/cache/slug.hpp"
#include "api_ctx.hpp"

#include "core/export_cbz.hpp"
#include "core/img.hpp"
#include "core/pages/pages_api.hpp"
#include "core/pages/pages_source.hpp"

#include <chrono>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>

#include <spdlog/spdlog.h>

namespace fs = std::filesystem;

#include "core/content.hpp"

namespace http::api {
namespace {

// pages-local-first D3: one silent page-list revalidation per release per
// process. ponytail: process lifetime only -- a site that rotates URLs inside
// one session is not covered; swap for a refreshed_at map with a TTL then.
bool claim_page_refresh(const std::string& plugin, const std::string& slug, const std::string& chapter_id) {
    static std::mutex mu;
    static std::set<std::string> claimed;
    const std::scoped_lock lock(mu);
    return claimed.emplace(plugin + '|' + slug + '|' + chapter_id).second;
}

// Gate state for hotlink_refresh_due (img.hpp): one refresh per plugin|slug
// per window; the mutex must wrap the check-and-set (crow workers race here).
std::mutex hotlink_mu;
std::map<std::string, long long>& hotlink_gate() {
    static std::map<std::string, long long> last;
    return last;
}

bool claim_hotlink(const std::string& plugin, const std::string& slug, long long now) {
    const std::scoped_lock lock(hotlink_mu);
    return hotlink_refresh_due(hotlink_gate(), now, plugin, slug);
}

} // namespace

// Content-serving routes: the reader page list, the pass-through image cache
// and the CBZ export (split from the http_api monolith; bodies verbatim).
void register_content(Ctx& c) {
    auto& app = c.app;
    auto& store = c.store;
    auto& plugin_pool = c.plugin_pool;
    auto& plugins = c.plugins;
    auto& images = c.images;

    // reader-page D1: ordered page URL list for the reader UI. Pages through
    // the stale layer; prev/next chapter resolved from a number-stable-sorted
    // copy of the list (design D3) so duplicate releases stay reachable. Each
    // entry is a host-rendered /cache/img URL (client never builds cache
    // paths -- design D1: ratio suffixes, v3 rel_path and host-side transforms
    // stay host-owned). An optional `ch_id` query param picks the exact release.
    CROW_ROUTE(app, "/api/pages/<string>/<string>/<double>")
    ([&](const crow::request& req, std::string plugin, std::string slug, double chd) -> crow::response {
        if (!valid_title_pair(plugin, slug)) {
            return crow::response{404, R"({"ok":false,"error":"unknown title"})"};
        }
        const std::string want_id = param(req, "ch_id"); // empty = number-only legacy path (design D1)
        // Skip-flagged chapters are hidden from the list, so the reader must not
        // walk into them either: prev/next resolution steps over these ids.
        std::set<std::string> hidden;
        for (const auto& [id, flags] : store.chapter_flags_list(plugin, slug)) {
            if ((static_cast<unsigned>(flags) & static_cast<unsigned>(std::to_underlying(ChapterFlag::kSkip))) != 0) {
                hidden.insert(id);
            }
        }
        crow::json::wvalue q;
        q["id"] = slug;
        const std::string chs_params = q.dump();
        // page-url rows carry the release's pages; no host-side total copy.
        std::string pages_error;
        // pages-local-first D3: a locally served release is remembered so the
        // revalidation below can tell whether its images are all on disk.
        std::string served_id;
        int served_pages = 0;
        const std::string body = on_pool(plugin_pool, [&] {
            // pages-local-first D1: the chapter rows are the permanent list, so
            // the release resolves locally and the plugin is only asked for a
            // pair with no rows at all (never opened).
            std::string chapter_list_env;
            {
                const auto seeds = store.chapters_list(plugin, slug);
                std::vector<std::pair<double, std::string>> rows;
                rows.reserve(seeds.size());
                for (const auto& s : seeds) {
                    rows.emplace_back(s.number, s.chapter_id);
                }
                if (!rows.empty()) {
                    chapter_list_env = chapters_envelope_from_rows(rows);
                }
            }
            if (chapter_list_env.empty()) {
                chapter_list_env = call_cached(store, plugin, "chapters", chs_params,
                                               [&] { return plugins.call(plugin, "chapters", chs_params); }, &plugins);
            }
            // Keep the chapters-level refusal (disabled/removed plugin) so an
            // unparsed chapter reports that reason instead of "unknown chapter".
            if (pages_error.empty()) {
                pages_error = envelope_error(chapter_list_env);
            }
            // `ch_id` wins when it matches an entry; otherwise the first number
            // match is the target (design D1/D2). The walk then prefers stored
            // rows over a parse, and falls back across same-number siblings when
            // a release's own parse yields nothing (per-entry upstream flakes,
            // comico 502s -- see pages_source).
            const PagesSource src = pick_pages_source(
                chapter_list_env, chd, want_id,
                [&](const std::string& id) { return store.chapter_pages_urls(plugin, slug, id); },
                [&](const std::string& id) {
                    crow::json::wvalue pages_q;
                    pages_q["id"] = id;
                    const std::string pages_params = pages_q.dump();
                    std::string env = call_cached(store, plugin, "pages", pages_params,
                                                  [&] { return plugins.call(plugin, "pages", pages_params); }, &plugins);
                    if (std::string e = envelope_error(env); !e.empty()) {
                        pages_error = std::move(e); // keep the real upstream reason for the 404 body
                    }
                    return env;
                });
            if (src.id.empty()) {
                return std::string{};
            }
            if (src.from_rows) {
                served_id = src.id;
                served_pages = static_cast<int>(pages_urls(src.envelope).size());
            } else {
                // chapter-store 2.2: page-url rows ride every parse (D4
                // replace-all); the reader-visible list stays the same shape.
                store.chapter_pages_replace(plugin, slug, src.id, pages_urls(src.envelope));
            }
            return build_pages_response(chapter_list_env, src.envelope,
                                        PagesCtx{.plugin = plugin,
                                                 .slug = slug,
                                                 .ch = chd,
                                                 .ch_id = src.id,
                                                 .hidden = hidden,
                                                 })
                .value_or(std::string{});
        });

        // pages-local-first D3: a local serve whose images are not all on disk
        // schedules one silent re-parse of that release -- signed page URLs
        // (comico `d=`, mangatown token/ttl) decay, and the next open should get
        // fresh ones. Fire-and-forget on the plugin pool; claim_page_refresh
        // admits one task per release per process.
        if (!body.empty() && !served_id.empty() && store.plugin_enabled(plugin) &&
            !core::content::chapter_cached(images.ns(plugin), slug, static_cast<int>(chd), served_pages, served_id) &&
            claim_page_refresh(plugin, slug, served_id)) {
            plugin_pool.detach_task([&store, &plugins, plugin, slug, served_id] {
                crow::json::wvalue q;
                q["id"] = served_id;
                const std::string params = q.dump();
                // call_cached, not plugins.call: `pages` is no longer opt-in, so
                // the wrap is exactly the disabled/orphan gate (a disabled plugin
                // must stay network-quiet) and nothing else.
                const auto pages = envelope_data(call_cached(
                    store, plugin, "pages", params, [&] { return plugins.call(plugin, "pages", params); }, &plugins));
                if (!pages || pages->empty()) {
                    return;
                }
                std::vector<std::string> urls;
                urls.reserve(pages->size());
                for (const auto& el : *pages) {
                    if (const auto* s = std::get_if<std::string>(&el.data)) {
                        urls.emplace_back(*s);
                    }
                }
                store.chapter_pages_replace(plugin, slug, served_id, urls);
                spdlog::debug("pages: revalidated {} {} {} ({} urls)", plugin, slug, served_id, urls.size());
            });
        }
        crow::response r;
        if (body.empty()) {
            r.code = 404;
            if (pages_error.empty()) {
                r.body = R"({"ok":false,"error":"unknown chapter"})";
            } else {
                crow::json::wvalue err;
                err["ok"] = false;
                err["error"] = pages_error;
                r.body = err.dump();
            }
        } else {
            r.body = body;
        }
        r.set_header("Content-Type", "application/json");
        return r;
    });

    // Image cache clear. {plugin,slug} = one title (pages); empty = all images.
    CROW_ROUTE(app, "/api/cache/clear-images").methods(crow::HTTPMethod::POST)([&](const crow::request& req) {
        glz::generic body;
        std::string plugin;
        std::string slug;
        if (!req.body.empty()) {
            if (glz::read_json(body, req.body) != glz::error_code{} || !body.is_object()) {
                crow::response r{400, R"({"ok":false,"error":"invalid json"})"};
                r.set_header("Content-Type", "application/json");
                return r;
            }
            const auto& o = body.get_object();
            const auto* p = o.find("plugin");
            const auto* s = o.find("slug");
            plugin = (p != o.end() && p->second.is_string()) ? p->second.get_string() : "";
            slug = (s != o.end() && s->second.is_string()) ? s->second.get_string() : "";
        }
        const std::size_t n = (!plugin.empty() && !slug.empty())
                                  ? images.purge_pair(plugin, slug, {})
                                  : images.purge_all_images();
        crow::json::wvalue out;
        out["ok"] = true;
        out["removed"] = static_cast<std::int64_t>(n);
        crow::response r{out};
        r.set_header("Content-Type", "application/json");
        return r;
    });

    // Serve-through image cache: hit = disk, miss+online = fetch+store+serve,
    // miss+offline = 404. Mime from the stored file's extension.
    // V3 (cache-layout-v3 D6): optional context params (plugin, slug, ch,
    // page, cover) drive the layout-specific landing path; a client-supplied
    // ratio is ignored — host sidecar is the source of truth (D3).
    CROW_ROUTE(app, "/cache/img")
    ([&](const crow::request& req) {
        // crow's query parser truncates a value at a nested '?' (proxy urls
        // like .../img?url=<enc> lose their tail), so take url verbatim from
        // raw_url: everything after "url=" up to the next '&' (D-none: hosts
        // with nested-query proxies, 4ucomics api/v1/img).
        std::string url{param(req, "url")};
        if (const auto raw = req.raw_url; !raw.empty()) {
            if (const auto q = raw.find("?url="); q != std::string::npos) {
                auto end = raw.find('&', q + 5);
                url = core::content::pct_decode(raw.substr(q + 5, end == std::string::npos ? std::string::npos : end - (q + 5)));
            }
        }
        if (url.empty()) {
            spdlog::debug("cache/img: no url, raw={} ref={} ua={}", req.raw_url,
                          req.get_header_value("Referer"), req.get_header_value("User-Agent"));
        }
        const bool cover = param(req, "cover") == "1" || param(req, "cover") == "true";
        const auto plugin = param(req, "plugin");
        const auto slug = param(req, "slug");
        const int ch = parse::to_chapter_int(param(req, "ch"));
        const int page = parse::to_int(param(req, "page"));
        const std::string ch_id = param(req, "ch_id");
        cache::Cache::CoverCtx cctx;
        cache::Cache::PageCtx pctx;
        if (cover) {
            cctx.cover = true;
            cctx.plugin = plugin;
            cctx.url = url;
        } else if (!plugin.empty() && !slug.empty() && ch >= 0 && page >= 1) { // ch 0 = prologue (comico)
            pctx = {.plugin = plugin, .slug = slug, .chapter = ch, .page = page, .chapter_id = ch_id};
        }
        const ImgReply r = serve_cached_image(images, url, cctx, pctx);
        // Hotlink-fail refresh (REQ-7): a page-context fetch failure can mean
        // the stored url is dead/hotlink-protected -- schedule one silent
        // page-list re-parse per plugin|slug per window (hotlink_refresh_due,
        // img.hpp) so the release's rows get fresh urls on the next /api/pages
        // read. ch_id comes from the query; without it there is no release.
        const bool refreshable = r.code == 404 || r.code == 502 || r.code == 504;
        if (refreshable && !pctx.plugin.empty() && !ch_id.empty() && store.plugin_enabled(plugin) &&
            claim_hotlink(plugin, slug,
                          std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now().time_since_epoch())
                              .count())) {
            plugin_pool.detach_task([&store, &plugins, plugin, slug, ch_id] {
                crow::json::wvalue q;
                q["id"] = ch_id;
                const std::string params = q.dump();
                const std::string pages_env = call_cached(
                    store, plugin, "pages", params, [&] { return plugins.call(plugin, "pages", params); }, &plugins);
                if (std::string e = envelope_error(pages_env); !e.empty()) {
                    spdlog::debug("pages: hotlink refresh parse failed {} {}: {}", plugin, slug, e);
                    return;
                }
                const auto pages = envelope_data(pages_env);
                if (!pages || pages->empty()) {
                    return;
                }
                std::vector<std::string> urls;
                urls.reserve(pages->size());
                for (const auto& el : *pages) {
                    if (const auto* s = std::get_if<std::string>(&el.data)) {
                        urls.emplace_back(*s);
                    }
                }
                if (!urls.empty()) {
                    store.chapter_pages_replace(plugin, slug, ch_id, urls);
                    spdlog::info("pages: hotlink refresh stored {} {} {} ({} urls)", plugin, slug, ch_id, urls.size());
                }
            });
        }
        crow::response res;
        res.code = r.code;
        res.compressed = false; // images are already compressed bytes
        if (r.code >= 400) {
            crow::json::wvalue err;
            err["ok"] = false;
            err["error"] = r.error_code.empty() ? "image_error" : r.error_code;
            err["detail"] = r.error_detail;
            err["url"] = url;
            err["plugin"] = plugin;
            err["slug"] = slug;
            err["chapter"] = ch;
            err["page"] = page;
            err["status"] = r.code;
            res.body = err.dump();
            res.set_header("Content-Type", "application/json");
            res.set_header("X-Img-Error", r.error_code.empty() ? "image_error" : r.error_code);
            // Keep detail header simple/copyable (single line).
            std::string detail = r.error_detail;
            for (char& c : detail) { if (c == '\n' || c == '\r') c = ' '; }
            res.set_header("X-Img-Error-Detail", detail);
        } else {
            res.body = r.body;
            res.set_header("Content-Type", std::string(r.mime));
            if (r.ratio_header) {
                res.set_header("X-Image-Ratio", *r.ratio_header);
            }
        }
        return res;
    });

    // cache-full probe for the detail page CBZ button: per-chapter gate.
    // Query: ?plugin=&slug=&ch=<n>&pages=<total> -> {"ok":true,"full":bool}
    CROW_ROUTE(app, "/api/cbz-ready")
    ([&](const crow::request& req) {
        const auto plugin = param(req, "plugin");
        const auto slug = param(req, "slug");
        const int ch = parse::to_chapter_int(param(req, "ch"));
        const int pages = parse::to_int(param(req, "pages"));
        const bool full = valid_title_pair(plugin, slug) &&
                          core::content::chapter_cached(images.ns(plugin), slug, ch, pages, param(req, "ch_id"));
        crow::json::wvalue out;
        out["ok"] = true;
        out["full"] = full;
        crow::response r{out};
        r.set_header("Content-Type", "application/json");
        return r;
    });

    // CBZ export (cache-layout D6): stream the cached tree as an in-memory zip;
    // empty/unknown slug = empty-but-valid zip, never 404.
    CROW_ROUTE(app, "/export/cbz")
    ([&](const crow::request& req) {
        crow::response res;
        const auto zip = cbz::build("data/cache", images.ns(param(req, "plugin")), param(req, "slug"));
        if (!zip) {
            res.code = 500;
            res.set_header("Content-Type", "text/plain");
            res.body = "export failed";
            return res;
        }
        res.body = *zip;
        res.compressed = false; // zip container, already deflate-packed
        res.set_header("Content-Type", "application/zip");
        res.set_header("Content-Disposition", "attachment; filename=\"" + param(req, "slug") + ".cbz\"");
        return res;
    });
}

} // namespace http::api
