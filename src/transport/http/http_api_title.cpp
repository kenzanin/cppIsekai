#include "api_ctx.hpp"

#include "core/title/title_data.hpp"

namespace http::api {

// manga-detail 1.1 detail data + related + chapters + forced refresh
// (split from the http_api monolith; bodies verbatim). The data path itself is
// core (core/title/title_data.hpp) -- these routes only map ApiOut.
void register_title(Ctx& c) {
    auto& app = c.app;
    auto& store = c.store;
    auto& db = c.db;
    auto& plugin_pool = c.plugin_pool;
    auto& plugins = c.plugins;

    // manga-detail 1.1: the detail-page data endpoints. Same envelope rules as
    // /plugin/<id>/<method>; keyed by our own slug, which is the title key the
    // cache layout and plugins mint. The page's Alpine layer consumes these.
    CROW_ROUTE(app, "/api/detail/<string>/<string>")
    ([&](const crow::request& /*req*/, const std::string& plugin, const std::string& slug) {
        return json_out(core::title::title_data(plugins, db, plugin_pool, store, plugin, slug, "detail"));
    });

    // detail-enrichment 2.1: related readings; same envelope and stale-serve
    // rules as /api/detail, plugin method "related".
    CROW_ROUTE(app, "/api/related/<string>/<string>")
    ([&](const crow::request& /*req*/, const std::string& plugin, const std::string& slug) {
        return json_out(core::title::title_data(plugins, db, plugin_pool, store, plugin, slug, "related"));
    });

    CROW_ROUTE(app, "/api/chapters/<string>/<string>")
    ([&](const crow::request& /*req*/, const std::string& plugin, const std::string& slug) {
        return json_out(core::title::title_data(plugins, db, plugin_pool, store, plugin, slug, "chapters"));
    });

    // manga-detail 1.2: forced refresh (design D3). Call-through both methods,
    // overwrite the stale entries on success; the first failure returns it and
    // leaves every cached entry untouched.
    CROW_ROUTE(app, "/api/refresh/<string>/<string>")
        .methods(crow::HTTPMethod::POST)(
            [&](const crow::request& /*req*/, const std::string& plugin, const std::string& slug) -> crow::response {
                const RefreshOutcome rr = refresh_title(store, db, plugin_pool, plugins, plugin, slug);
                switch (rr.result) {
                case RefreshResult::kRejected:
                    return crow::response{404, R"({"ok":false,"error":"unknown title"})"};
                case RefreshResult::kDisabled:
                    return json_out({200, R"J({"ok":false,"error":"plugin disabled (no new connection)"})J"});
                case RefreshResult::kOrphan:
                    return json_out({200, R"({"ok":false,"error":"plugin removed"})"});
                case RefreshResult::kUpstreamFailed: {
                    const std::string body =
                        std::string(R"({"ok":false,"error":"refresh failed: )") + rr.failed_method + "\"}";
                    return json_out({502, body}); // upstream plugin call failed, not the route
                }
                case RefreshResult::kOk:
                    return json_out({200, R"({"ok":true})"});
                }
                return json_out({500, R"({"ok":false,"error":"refresh failed"})"});
            });
}

} // namespace http::api
