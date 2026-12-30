#pragma once

/** \file img.hpp
 *  \brief Pure core of GET /cache/img -- no crow, so tests run without a
 *  server: cache hit serves disk, miss fetches+stores then serves, failed
 *  fetch 404s. */

#include "core/cache/cache.hpp"

#include <string>
#include <string_view>

namespace core::img {

/** \brief Host of an http(s) URL, between "scheme://" and the next "/";
 *  the whole key when no scheme separator is present. */
inline std::string url_host(std::string_view url) {
    const auto scheme = url.find("://");
    if (scheme == std::string_view::npos) {
        return std::string(url);
    }
    const auto end = url.find('/', scheme + 3);
    return end == std::string_view::npos ? std::string(url.substr(scheme + 3)) : std::string(url.substr(scheme + 3, end - scheme - 3));
}

/** \brief True when body is an HTML/challenge page instead of an image. */
inline bool looks_like_challenge_html(std::string_view b) {
    const auto contains = [&](std::string_view s) { return b.contains(s); };
    return contains("<!DOCTYPE html") || contains("<!doctype html") ||
           contains("<html") || contains("cf-chl") ||
           contains("Browser verification") || contains("Just a moment") ||
           contains("livehash.js");
}

} // namespace core::img


#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>

/** \brief Content-Type by file extension (cache stores the url's lowercased
 *  ext); unknown or absent -> octet-stream. */
inline const char* image_mime(std::string_view name) {
    const std::string_view ext = name.substr(name.find_last_of('.') + 1);
    if (ext == "jpg" || ext == "jpeg") {
        return "image/jpeg";
    }
    if (ext == "png") {
        return "image/png";
    }
    if (ext == "gif") {
        return "image/gif";
    }
    if (ext == "webp") {
        return "image/webp";
    }
    if (ext == "avif") {
        return "image/avif";
    }
    if (ext == "jxl") {
        return "image/jxl";
    }
    if (ext == "svg") {
        return "image/svg+xml";
    }
    return "application/octet-stream";
}

/** \brief The page-URL fragment convention split off \p raw: `#bytes=a-b` is
 *  a Range spec, `#ref=<url>` a per-URL Referer override (a CDN whose referer
 *  is not the plugin's site, e.g. a comick-backed aggregator's fallback
 *  urls), and \p url is what goes on the wire. Either key may come first;
 *  a ref value must be `&`-free (origin or path, no query). */
struct ImgFragments {
    std::string url;
    std::string range;
    std::string referer;
};

inline ImgFragments img_split_fragments(std::string_view raw) {
    ImgFragments f;
    f.url = std::string(raw);
    const auto hash = raw.find('#');
    if (hash == std::string_view::npos) {
        return f;
    }
    f.url = std::string(raw.substr(0, hash));
    std::string_view rest = raw.substr(hash + 1);
    while (!rest.empty()) {
        const auto amp = rest.find('&');
        const std::string_view kv = rest.substr(0, amp);
        rest = amp == std::string_view::npos ? std::string_view{} : rest.substr(amp + 1);
        if (kv.starts_with("bytes=")) {
            f.range = std::string(kv.substr(6));
        } else if (kv.starts_with("ref=")) {
            f.referer = std::string(kv.substr(4));
        }
    }
    return f;
}

/** \brief True when a fetch answer carries image bytes: a 2xx whose
 *  content-type is an image type (absent counts as unknown, not a refusal).
 *  Some edges answer a bot/hotlink interstitial with 200 text/html, which the
 *  image fetch retries instead of storing. Packed/range-sliced images (the
 *  reimanga .rpk chapters) arrive as application/octet-stream, so that type
 *  is accepted only when \p body carries a known image magic. Other types
 *  are never sniffed: a `text/html` interstitial stays a refusal. */
inline bool img_looks_image(long status, std::string_view content_type, std::string_view body = {}) {
    if (status < 200 || status >= 300) {
        return false;
    }
    if (content_type.empty() || content_type.starts_with("image/")) {
        return true;
    }
    if (!content_type.starts_with("application/octet-stream") &&
        !content_type.starts_with("binary/octet-stream")) {
        return false;
    }
    if (body.starts_with("RIFF") || body.starts_with("\x89PNG") || body.starts_with("\xFF\xD8\xFF") ||
        body.starts_with("GIF8")) {
        return true;
    }
    return body.size() >= 12 && body.substr(4, 4) == "ftyp"; // AVIF/HEIF ISO-BMFF box
}

// Status / body / mime of the /cache/img answer.
struct ImgReply {
    int code{};
    std::string body;
    std::string_view mime = "application/octet-stream";
    std::optional<std::string> ratio_header; // X-Image-Ratio, covers only
    std::string error_code;   // machine-readable failure code
    std::string error_detail; // copyable detail
};

/** \brief The /cache/img answer for \p url: 200+body+mime on hit, structured
 *  error on miss/failure. */
inline ImgReply serve_cached_image(
    cache::Cache& images, std::string_view url,
    const cache::Cache::CoverCtx& cover_ctx = {},
    const cache::Cache::PageCtx& page_ctx = {}) {
    const auto out = images.img_ensure_ex(std::string(url), cover_ctx, page_ctx);
    if (!out.path) {
        return {.code = out.error.http_status != 0 ? out.error.http_status : 404,
                .body = {},
                .mime = "application/json",
                .ratio_header = std::nullopt,
                .error_code = out.error.code.empty() ? "image_error" : out.error.code,
                .error_detail = out.error.detail};
    }
    std::ifstream f(*out.path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    auto reply = ImgReply{.code = 200, .body = ss.str(), .mime = image_mime(*out.path), .ratio_header = std::nullopt};
    if (cover_ctx.cover) {
        const double ratio = cache::Cache::ratio_of_name(std::filesystem::path(*out.path).filename().string());
        if (ratio > 0.0) {
            reply.ratio_header = std::to_string(ratio);
        }
    }
    return reply;
}

/** \brief Once-per-plugin|slug-per-window gate for the hotlink-fail refresh
 *  (REQ-7): pure, clock injected, so test_http_img drives the window without
 *  sleeps. The route wraps this with steady_clock and the pool task. */
inline bool hotlink_refresh_due(std::map<std::string, long long>& last, long long now_ms,
                                const std::string& plugin, const std::string& slug,
                                long long window_ms = 10LL * 60 * 1000) {
    const auto it = last.find(plugin + '|' + slug);
    if (it != last.end() && now_ms - it->second < window_ms) {
        return false;
    }
    last[plugin + '|' + slug] = now_ms;
    return true;
}
