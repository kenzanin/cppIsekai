#include "core/assets/assets.hpp"
#include "http.hpp"
#include "http_routes.hpp"

#include "assets_loader.hpp"


#include "core/img.hpp" // img_looks_image

#include <string_view>

namespace {
bool looks_like_challenge_html(const std::string& b) {
    return b.contains("<!DOCTYPE html") || b.contains("<!doctype html") ||
           b.contains("<html") || b.contains("cf-chl") ||
           b.contains("Browser verification") || b.contains("Just a moment");
}
std::string url_host(const std::string& url) {
    const auto scheme = url.find("://");
    if (scheme == std::string::npos) return url;
    const auto end = url.find('/', scheme + 3);
    return end == std::string::npos ? url.substr(scheme + 3) : url.substr(scheme + 3, end - scheme - 3);
}
} // namespace

#include "core/fetch/fetch.hpp"
#include "core/plugin/http_client.hpp" // cookie_jar_path: one owner for the plugin jar path
#include "core/reader/cover_worker.hpp"
#include "core/reader/worker.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>

// The image-cache fetcher rides the same one engine as every plugin fetch
// (change fetch-single-engine-wreq): the curl CLI subprocess, the second TLS
// stack and the MangaDex exception are gone. Range slices, jar, UA and Referer
// are plain request fields now.
cache::Fetcher makeCurlFetcher(const std::string& proxy, const plugin::Host& plugins) {
    auto rich = makeRichCurlFetcher(proxy, plugins);
    return [rich](const std::string& raw_url, const std::string& plugin) -> std::optional<std::string> {
        return rich(raw_url, plugin).body;
    };
}

cache::ImgFetcher makeRichCurlFetcher(const std::string& proxy, const plugin::Host& plugins) {
    return [&plugins, proxy](const std::string& raw_url, const std::string& plugin) -> cache::ImgFetchResult {
        // Byte-slice convention for packed chapters (reimanga: one .rpk is a
        // concatenation of webp pages): a page URL carries `#bytes=a-b`, the
        // fragment never reaches the wire, and a Range GET pulls one page out.
        // `#ref=<url>` overrides the referer for one URL (godacomic's fallback
        // urls live on a comick CDN that wants the comick page as referer).
        // ponytail: the fragment rides inside the /cache/img `url` param, so
        // the cache key already differs per page and no ABI change is needed.
        const ImgFragments frag = img_split_fragments(raw_url);
        const std::string& url = frag.url;
        const std::string& range = frag.range;
        const plugin::Host::ImageFetch ifx = plugins.image_fetch(plugin);
        fetch::Request rq;
        rq.url = url;
        // A dead image host can accept the connection and never answer (CF
        // tarpit), so bound page-image waits well below the global 30s plugin
        // timeout: the reader shows a failed image instead of freezing.
        rq.timeout_ms = 8000;
        rq.no_retry = true; // a dead host gets ONE short wait, not engine retry x2
        rq.profile = ifx.profile; // manifest pin; empty -> engine default
        // CF challenge zones mint httpOnly cookies in the host browser; the
        // image fetch shares the plugin jar so cf_clearance keeps working.
        const std::string jar = plugin::cookie_jar_path(plugin);
        if (std::error_code ec; std::filesystem::exists(jar, ec) && !ec) {
            rq.cookie_jar = jar;
        }
        // cf_clearance is bound to the UA that solved the challenge; echo it.
        rq.ua_header = ifx.ua;
        const std::string referer = frag.referer.empty() ? plugins.image_referer_for_url(url, plugin) : frag.referer;
        if (!referer.empty() && referer != "none") { // "none": sentinel, no header
            rq.headers = {{"Referer", referer}};
        }
        // Image semantics, not a document navigation: the emulation's default
        // sec-fetch triple (mode=navigate, dest=document) makes some CDNs
        // (mangak's tx.tvzk* hosts) answer 403 to an otherwise valid fetch.
        rq.headers.emplace_back("sec-fetch-dest", "image");
        rq.headers.emplace_back("sec-fetch-mode", "no-cors");
        rq.headers.emplace_back("sec-fetch-site", "cross-site");
        if (!range.empty()) {
            rq.headers.emplace_back("Range", "bytes=" + range);
        }
        const fetch::Result r = fetch::sync(rq, proxy);
        const auto content_type = [](const fetch::Result& res) {
            const auto it = res.headers.find("content-type");
            return it == res.headers.end() ? std::string{} : it->second;
        };
        const std::string host = url_host(url);
        if (r.error.empty() && img_looks_image(r.status, content_type(r), r.body)) {
            return {r.body, {}};
        }
        // No response at all (timeout/reset): the plain retry would only repeat
        // the same dead wait, so fail once. The retry below is for a RESPONSE
        // that was a bot interstitial, which a transport error never is.
        if (!r.error.empty()) {
            const bool timeout = r.error.contains("timeout") || r.error.contains("Timeout") || r.error.contains("timed out");
            return {{}, {timeout ? "timeout" : "transport_error",
                         std::string(timeout ? "image fetch timeout" : "image fetch transport error") +
                             " after " + std::to_string(rq.timeout_ms) + "ms: " + r.error +
                             " (host=" + host + ", plugin=" + plugin + ")",
                         timeout ? 504 : 502, r.status}};
        }
        // Browser-fingerprinted requests get a bot/hotlink interstitial from some
        // edges (uploads.mangadex.org answers 200 text/html to a Chrome profile),
        // so one retry drops the emulation, the referer and the spoofed UA.
        // ponytail: unconditional single retry; make it a manifest knob when a
        // second host needs a different recovery.
        fetch::Request honest = rq;
        honest.plain = true;
        honest.profile.clear();
        honest.ua_header = "cppIsekai/1.0";
        honest.headers.clear();
        if (!range.empty()) {
            honest.headers.emplace_back("Range", "bytes=" + range);
        }
        const fetch::Result r2 = fetch::sync(honest, proxy);
        if (r2.error.empty() && img_looks_image(r2.status, content_type(r2), r2.body)) {
            return {r2.body, {}};
        }
        const fetch::Result& bad = (r2.error.empty() ? r2 : r);
        const std::string ct = content_type(bad);
        const bool challenge = bad.error.empty() && looks_like_challenge_html(bad.body);
        if (!bad.error.empty()) {
            const bool timeout = bad.error.contains("timeout") || bad.error.contains("Timeout") || bad.error.contains("timed out");
            return {{}, {timeout ? "timeout" : "transport_error",
                         std::string(timeout ? "image fetch timeout" : "image fetch transport error") +
                             ": " + bad.error + " (host=" + host + ", plugin=" + plugin + ")",
                         timeout ? 504 : 502, bad.status}};
        }
        return {{}, {challenge ? "cloudflare_challenge" : "upstream_not_image",
                     std::string(challenge ? "upstream returned HTML/challenge page instead of image (possible Cloudflare/bot block/hotlink protection)"
                                           : "upstream returned non-image response") +
                         " (status=" + std::to_string(bad.status) + ", content-type=" + (ct.empty()?"?":ct) +
                         ", host=" + host + ", plugin=" + plugin + ")",
                     bad.status >= 400 ? static_cast<int>(bad.status) : 502, bad.status}};
    };
}

void serve(Store& store, BS::thread_pool<>& db, BS::thread_pool<>& plugin_pool, plugin::Host& plugins, LogBuffer& logs,
           cache::Cache& images, const std::string& bind, int port, const std::string& ini_path, const config::Overrides& overrides,
           const std::string& templates_dir) {
    crow::SimpleApp app;
    // ponytail: crow deflate/gzip on dynamic text bodies (HTML/JSON/WS-less);
    // static .br assets set res.compressed=false themselves via br_asset, and
    // binary/image/zip bodies opt out per-route. Compression of already-
    // compressed bytes would waste CPU and bloat.
    app.use_compression(crow::compression::GZIP);
    crow::mustache::set_base(templates_dir);
    assets::install_mustache_loader(); // in-memory asset root over crow's mustache loader

    // Image-cache 3.3: one background prefetcher over the shared img cache;
    // woken only by the two reader endpoints below, stopped at scope exit.
    reader::Worker prefetch{images};
    // Cover prefetcher: separate worker from the page window; woken by the
    // library/grid render, cache-first (disk hit = no fetch).
    reader::CoverWorker covers{images};

    // Static: prefer precompressed .br (vendored js); fall back to crow's
    // built-in static handler for anything we don't handle here.
    http::register_static(app);

    http::register_pages(app, store, db, logs, covers);
    http::register_api(app, store, db, plugin_pool, plugins, images, prefetch, covers, ini_path, overrides);

    // 16 workers: plugin-backed handlers block on slow upstreams (browser
    // navigations 45s); 4 let a down site starve /health and every other page.
    app.bindaddr(bind).port(port).concurrency(16).run();
}
