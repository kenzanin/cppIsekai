#include "core/cache/cache.hpp"

#include "cache_internal.hpp"

#include "core/cache/sha1.hpp"
#include "core/cache/transcode.hpp"

#include <filesystem>
#include <string_view>
#include <spdlog/spdlog.h>

namespace fs = std::filesystem;

namespace {
// transcode() falls back to raw bytes on decode failure, so a 200 HTML
// challenge page would otherwise be cached as an image.
bool looks_like_challenge_html(const std::string& b) {
    const auto contains = [&](std::string_view s) {
        return b.contains(s);
    };
    return contains("<!DOCTYPE html") || contains("<!doctype html") ||
           contains("<html") || contains("cf-chl") ||
           contains("Browser verification");
}

/** \brief Host of an http(s) URL, between "scheme://" and the next "/";
 *  the whole key when no scheme separator is present (test fake keys). */
std::string url_host(const std::string& url) {
    const auto scheme = url.find("://");
    if (scheme == std::string::npos) {
        return url;
    }
    const auto end = url.find('/', scheme + 3);
    return end == std::string::npos ? url.substr(scheme + 3) : url.substr(scheme + 3, end - scheme - 3);
}
} // namespace

namespace cache {

std::optional<std::string> Cache::img_store(const std::string& key, const std::string& body, const CoverCtx& cover_ctx, const PageCtx& page_ctx, const std::string& ext_override) {
    // V3 layout (D1-D4): cover -> <plugin>/cover/<urlhash16>.<ext> + sidecar;
    // page -> <plugin>/manga/<slug>/ch<n>-<id8>/pNNN.<ext> via page_rel.
    // No placement context -> store nothing: the img pool has no sha fallback
    // (D5), every file lives under a plugin namespace. ext_override (transcode
    // target ext) wins, else extension derived from the key.
    const std::string ext = ext_override.empty() ? internal::ext_of(key) : ext_override;
    std::string rel;
    if (cover_ctx.cover) {
        const auto h = sha1_hex(cover_ctx.url.empty() ? key : cover_ctx.url).substr(0, 16);
        rel = internal::cover_rel(cover_ctx.plugin.empty() ? std::string("common") : ns(cover_ctx.plugin), h, ext,
                                  cover_ctx.w > 0 && cover_ctx.h > 0
                                      ? static_cast<double>(cover_ctx.w) / static_cast<double>(cover_ctx.h)
                                      : 0.0);
    } else if (page_ctx.plugin.empty() || page_ctx.slug.empty() || page_ctx.chapter < 0 || page_ctx.page < 1) {
        return std::nullopt; // no placement context: nothing to name the file
    } else {
        rel = internal::page_rel(ns(page_ctx.plugin), page_ctx.slug, page_ctx.chapter, page_ctx.page, page_ctx.chapter_id) +
              "." + ext;
    }

    const std::scoped_lock lock(mu_);
    auto stored = persist_locked((fs::path(conf_.root) / "img" / rel).string(), body);
    if (!stored) {
        return std::nullopt;
    }
    return stored;
}

void Cache::set_img_limit(std::function<int(const std::string&)> limit) { img_limit_ = std::move(limit); }

void Cache::set_img_enabled(std::function<bool(const std::string&)> enabled) { img_enabled_ = std::move(enabled); }

std::optional<std::string> Cache::img_ensure(const std::string& key, const CoverCtx& cover_ctx,
                                             const PageCtx& page_ctx) {
    return img_ensure_ex(key, cover_ctx, page_ctx).path;
}

Cache::ImgEnsureResult Cache::img_ensure_ex(const std::string& key, const CoverCtx& cover_ctx,
                                            const PageCtx& page_ctx) {
    // Hit: extension-free lookup, any stored format serves (mid-flight
    // format switch, D2). Miss: fetch -> transcode -> img_store layout.
    // ponytail: lock/unlock per section — cover_serve takes mu_ itself,
    // so it must run outside this lock.
    // Stale-hit guard: entries_ is boot-scan in-memory; a file deleted under
    // us (manual cache wipe) would otherwise serve a 200-empty-body blank
    // instead of falling through to fetch. ponytail: exists() per hit costs
    // one stat; the real fix is FS-watch invalidation, add if wipes get hot.
    // ponytail: exists()/erase run OUTSIDE mu_ — alive() is never called
    // under the lock (std::mutex would deadlock); erase is idempotent.
    const auto alive = [this](const std::string& p) {
        if (fs::exists(p)) {
            return true;
        }
        const std::scoped_lock lock(mu_);
        entries_.erase(p);
        spdlog::debug("cache: img stale index entry dropped {}", p);
        return false;
    };

    // No placement context (neither a cover nor a complete page): there is no
    // path to look up and none to store, so do not fetch either (D5).
    if (!cover_ctx.cover && (page_ctx.plugin.empty() || page_ctx.slug.empty() || page_ctx.chapter < 0 ||
                             page_ctx.page < 1)) {
        spdlog::debug("cache: img no placement context, refusing {}", key);
        return {{}, {"missing_context","missing image placement context (need cover or plugin+slug+ch+page)",400,0}};
    }

    std::optional<std::string> hit; // candidate chosen under lock, verified outside
    {
        const std::scoped_lock lock(mu_);
        if (!cover_ctx.cover) {
            const std::string prefix = internal::page_rel(ns(page_ctx.plugin), page_ctx.slug, page_ctx.chapter,
                                                          page_ctx.page, page_ctx.chapter_id) +
                                       ".";
            for (const auto& [path, _] : entries_) {
                if (path.contains(prefix) && !path.ends_with(".json")) {
                    hit = path;
                    break;
                }
            }
            if (!hit) {
                spdlog::debug("cache: img ctx-miss, fetching {} (ch{} p{} {})", key, page_ctx.chapter, page_ctx.page,
                              page_ctx.slug);
            }
        }
    }
    if (hit && !alive(*hit)) {
        hit.reset(); // deleted under us: fall through to fetch
    }
    if (hit) {
        const std::scoped_lock lock(mu_);
        auto it = entries_.find(*hit);
        if (it != entries_.end()) {
            it->second.tick = ++tick_; // recency bump
        }
        spdlog::debug("cache: img hit {} ({})", *hit, key);
        return {*hit, {}};
    }
    if (cover_ctx.cover) {
        auto hit = cover_serve(cover_ctx.plugin, cover_ctx.url.empty() ? key : cover_ctx.url);
        if (hit && alive(*hit)) {
            const std::scoped_lock lock(mu_);
            auto it = entries_.find(*hit);
            if (it != entries_.end()) {
                it->second.tick = ++tick_;
            }
            return {*hit, {}};
        }
        spdlog::debug("cache: img cover-miss, fetching {} (plugin={})", key, cover_ctx.plugin);
    }

    const std::string plugin = !cover_ctx.plugin.empty() ? cover_ctx.plugin : page_ctx.plugin;
    // Disabled plugin: disk hits above still serve, but a miss must not open a
    // connection (plugin-lifecycle read-only promise, extended to images).
    if (img_enabled_ && !img_enabled_(plugin)) {
        spdlog::debug("cache: img miss, plugin disabled (no fetch) {} (plugin={})", key, plugin);
        return {{}, {"plugin_disabled","plugin is disabled: " + plugin,409,0}};
    }
    // Per-(host, plugin) in-flight gate (REQ-cache-layout-14, was serial per
    // host in -13): CF-hosted CDNs (mkissa's ytimgf) 403/tarpit bursts, so
    // the default permit count is 1; tolerant plugins raise it via manifest
    // image_concurrency. Gate around fetch_() only — hits above never take
    // it, distinct (host, plugin) pairs gate independently. host_mu_ is
    // never held across fetch_.
    std::counting_semaphore<>* gate = nullptr;
    if (!cover_ctx.cover) { // covers stay parallel: grids fan out, CDNs don't gate them
        const std::string gkey = url_host(key) + '|' + plugin;
        const std::scoped_lock hlock(host_mu_);
        const auto [it, inserted] = host_gates_.try_emplace(gkey, img_limit_ ? img_limit_(plugin) : 1);
        gate = &it->second;
    }
    ImgFetchResult fr;
    {
        struct Permit { // RAII: acquire before fetch, release after (no-op for covers)
            std::counting_semaphore<>* s{};
            explicit Permit(std::counting_semaphore<>* sem) : s(sem) {
                if (s != nullptr) {
                    s->acquire();
                }
            }
            ~Permit() {
                if (s != nullptr) {
                    s->release();
                }
            }
        } p(gate);
        fr = img_fetch_ ? img_fetch_(key, plugin) : ImgFetchResult{{}, {"fetch_unavailable","image fetcher unavailable",500,0}};
    }
    if (!fr.body) {
        spdlog::debug("cache: img fetch failed {} ({}) (cover={} plugin={} slug={} ch{} p{})", key,
                      fr.error.detail, cover_ctx.cover, cover_ctx.plugin, page_ctx.slug, page_ctx.chapter, page_ctx.page);
        if (fr.error.code.empty()) fr.error = {"fetch_failed","image fetch failed",502,0};
        return {{}, fr.error};
    }
    if (looks_like_challenge_html(*fr.body)) {
        spdlog::warn("cache: img rejected non-image body {} ({} B, plugin={})", key, fr.body->size(), plugin);
        return {{}, {"cloudflare_challenge","upstream returned HTML/challenge page instead of image (possible Cloudflare/bot block)",502,0}};
    }
    const std::string raw = std::move(*fr.body);

    const auto tc = transcode(raw, conf_.image_format, cover_ctx.cover ? static_cast<int>(conf_.cover_max_px) : 0);
    if (tc.bytes.empty()) {
        spdlog::debug("cache: img transcode failed {} ({} B raw)", key, raw.size());
        return {{}, {"transcode_failed","image decode/transcode failed",502,0}};
    }
    CoverCtx ctx = cover_ctx;
    if (tc.width > 0) { // decoded: host dims are source of truth (D3)
        ctx.w = tc.width;
        ctx.h = tc.height;
    }
    auto stored = img_store(key, tc.bytes, ctx, page_ctx, tc.ext);
    if (stored) {
        spdlog::debug("cache: img stored {} ({} B)", *stored, tc.bytes.size());
        return {*stored, {}};
    }
    return {{}, {"store_failed","failed to store image in cache",500,0}};
}

std::optional<std::string> Cache::cover_serve(const std::string& plugin, const std::string& url) {
    // Extension-free lookup (D1): entries_ keys are full on-disk paths
    // (<root>/img/...); covers land at <root>/img/<plugin>/cover/<sha1(url)-16>-<r4>.<ext>.
    // Match the tail (hash prefix, any ratio suffix and ext).
    const std::scoped_lock lock(mu_);
    const std::string tail =
        "img/" + (plugin.empty() ? std::string("common") : ns(plugin)) + "/cover/" + sha1_hex(url).substr(0, 16) + "-";
    for (const auto& [path, _] : entries_) {
        if (path.contains(tail)) {
            return path;
        }
    }
    return std::nullopt;
}

} // namespace cache
