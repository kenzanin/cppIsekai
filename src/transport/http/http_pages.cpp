#include "core/plugin/url_codec.hpp"
#include "http_pages_context.hpp"
#include <glaze/glaze.hpp>
#include <spdlog/spdlog.h>
#include "core/enrich/enrich_internal.hpp"
#include "http_routes.hpp"

#include "core/assets/assets.hpp"

#include <utility>

#include <fstream>
#include <iterator>
#include <sstream>


#include <string>


namespace http {

void register_pages_library(crow::SimpleApp&, Store&, BS::thread_pool<>&, LogBuffer&, reader::CoverWorker&);
void register_pages_misc(crow::SimpleApp&, Store&, BS::thread_pool<>&, LogBuffer&, reader::CoverWorker&);

void register_pages(crow::SimpleApp& app, Store& store, BS::thread_pool<>& db, LogBuffer& logs,
                    reader::CoverWorker& covers) {
    register_pages_library(app, store, db, logs, covers);
    register_pages_misc(app, store, db, logs, covers);
}


} // namespace http

namespace {
void br_asset(const crow::request& req, crow::response& res, const char* path, const char* mime,
              const char* cache = "public, max-age=31536000, immutable") {
    // Serve precompressed brotli body when the client advertises it; else
    // fall back to the plain sibling (must exist). Content-Encoding: br is
    // only set on the .br branch, never on the plain one.
    // Out-param on purpose: crow's response move assignment drops the
    // `compressed` flag, so a response returned by value would get gzip'd on
    // top of the brotli body (browser decodes gzip, gets brotli, JS explodes).
    const std::string ae = req.get_header_value("Accept-Encoding");
    const bool wants_br = ae.contains("br");
    std::string body;
    bool served_br = false;
    bool found = false;
    // [assets] in-memory root wins when present; .br first, plain next.
    if (const auto* mem = assets::read(std::string(path) + ".br")) {
        body = *mem;
        served_br = true;
        found = true;
    } else if (const auto* mem = assets::read(path)) {
        body = *mem;
        found = true;
    }
    if (!found) {
        // Vendored assets ship .br only; fall back to it even for clients that
        // did not advertise br (brotli is universal in modern browsers).
        // Disk layout: src/ui/web/<path> (repo) with legacy <path> fallback.
        const std::string rel = std::string(path);
        const std::string web = "src/ui/web/" + rel;
        auto try_open = [&](const std::string& p) { return std::ifstream(p, std::ios::binary); };
        std::string file = wants_br ? web + ".br" : web;
        std::ifstream f = try_open(file);
        if (!f) { file = wants_br ? rel + ".br" : rel; f = try_open(file); }
        if (!f) { file = web + ".br"; f = try_open(file); served_br = true; }
        if (!f) { file = rel + ".br"; f = try_open(file); served_br = true; }
        if (!f) {
            res.code = 404;
            res.end();
            return;
        }
        if (!served_br) served_br = wants_br || file.ends_with(".br");
        std::stringstream ss;
        ss << f.rdbuf();
        body = ss.str();
    }
    res.body = std::move(body);
    res.compressed = false; // precompressed (br or plain bytes) — never re-deflate
    res.set_header("Content-Type", mime);
    if (served_br) {
        res.set_header("Content-Encoding", "br");
    }
    res.set_header("Cache-Control", cache);
    res.end();
}

crow::response favicon_response() {
    crow::response res;
    const std::string* mem = assets::read("icon/tray.png");
    if (mem == nullptr) {
        mem = assets::read("assets/tray.png"); // pack-assets keeps the repo path
    }
    std::string body;
    if (mem != nullptr) {
        body = *mem;
    } else {
        std::ifstream f("assets/tray.png", std::ios::binary);
        if (!f) {
            res.code = 404;
            return res;
        }
        body.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    res.body = std::move(body);
    res.set_header("Content-Type", "image/png");
    res.set_header("Cache-Control", "public, max-age=86400");
    return res;
}
} // namespace

void http::register_static(crow::SimpleApp& app) {
    // The browser tab icon is the same PNG the system tray uses, so the two
    // identities never drift. Both names are served for old bookmarks.
    CROW_ROUTE(app, "/favicon.png")([] { return favicon_response(); });
    CROW_ROUTE(app, "/favicon.ico")([] { return favicon_response(); });
    CROW_ROUTE(app, "/static/htmx.min.js")([](const crow::request& req, crow::response& res) {
        br_asset(req, res, "static/htmx.min.js", "application/javascript");
    });
    CROW_ROUTE(app, "/static/marked.min.js")([](const crow::request& req, crow::response& res) {
        br_asset(req, res, "static/marked.min.js", "application/javascript");
    });
    CROW_ROUTE(app, "/static/mermaid.min.js")([](const crow::request& req, crow::response& res) {
        br_asset(req, res, "static/mermaid.min.js", "application/javascript");
    });
    CROW_ROUTE(app, "/static/alpine.min.js")([](const crow::request& req, crow::response& res) {
        br_asset(req, res, "static/alpine.min.js", "application/javascript");
    });
    // Compiled Tailwind CSS (no CDN-style runtime JIT in the browser).
    // Revalidate each load: the stylesheet is regenerated by `xmake js`.
    CROW_ROUTE(app, "/static/app.css")([](const crow::request& req, crow::response& res) {
        br_asset(req, res, "static/app.css", "text/css", "no-cache");
    });
    // App JS: revalidate each load -- these change with releases, unlike vendored libs.
    CROW_ROUTE(app, "/static/detail.js")([](const crow::request& req, crow::response& res) {
        br_asset(req, res, "static/detail.js", "application/javascript", "no-cache");
    });
    CROW_ROUTE(app, "/static/reader.js")([](const crow::request& req, crow::response& res) {
        br_asset(req, res, "static/reader.js", "application/javascript", "no-cache");
    });
}
