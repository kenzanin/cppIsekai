#pragma once

/** \file plugin.hpp
 *  \brief Plugin discovery, sandboxing, host tools, ABI envelope dispatch.
 *
 * Layout: one folder per plugin under Config::dir with main.json (manifest),
 * the entry script (main.lua) and an optional logo file. Contract: host calls
 * handle({api, method, params}); the plugin answers {ok=true, data=...} or
 * {ok=false, error=...}. */

#include "fs.hpp" // plugin::fs_read -- confined read-only file helper (also drags <filesystem>/<fstream> for embedders)
#include <curl/curl.h>
#include <BS_thread_pool.hpp>

#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <vector>

class Store;

namespace plugin {

/** \brief Bump when the envelope/param contract changes; plugins with a newer
 *  api are skipped at load (older ones run best-effort). */
constexpr int kHostApi = 1;

/** \brief Live default-profile cell (task 1.2): POST /config swaps the value
 *  through Host::set_default_profile; the runtimes read it per call. Points
 *  into Host::Impl -- stable for the Host's lifetime. */
using LiveProfile = std::atomic<std::shared_ptr<const std::string>>;

struct Config {
    std::string dir = "data/plugins";
    long fetch_timeout_ms = 30000;
    std::string fetch_profile = "chrome116";
    // Instruction budget for the Lua count hook, in ~instructions (hook fires
    // per 1000 vm instructions).
    long instruction_budget = 5000000;
    // Open the Lua debug library (off: debug.sethook could lift the budget hook).
    bool lua_debug = false;

    // Host-wide outbound proxy (ini [server] proxy); the fetch gate applies
    // it to every handle; empty = direct.
    std::string proxy;

    // Second scan root for metadata-only enrichment plugins (ini [paths]
    // enrichment_dir). Same runtimes and host tools as scraper plugins; their
    // capability is tagged `enrichment` and they never enter the scraper
    // registry (/plugins). Empty disables the enrichment scan.
    std::string enrichment_dir = "data/enrichment";
};

struct PluginInfo {
    std::string id, name, version, runtime, entry, website, image_referer, image_profile, image_ua;
    int image_concurrency{1}; // per-host in-flight img fetch limit (clamped 1..8; default serial)
    std::vector<std::string> capabilities;
    std::map<std::string, std::int64_t> cache_ttl; // per-method api_cache TTL override (seconds; absent = host default)
    int api{};
    std::string dir;
};

/** \brief Last finished call per plugin; in-memory, resets on restart. */
struct CallHealth {
    bool ok{true};
    std::string error; // empty when ok
    std::int64_t at{}; // unix seconds
};

class Host; // fwd: Impl defined in plugin.cpp as plugin::Host::Impl

/** \brief Registry + runtime holder. One instance for the process; safe to
 *  call from pool threads. */
class Host {
public:
    explicit Host(Config conf);
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    /** \brief Rescan dir, rebuild every runtime, upsert survivors into Store.
     *  Returns the number of plugins kept. A broken plugin logs a warning and
     *  never aborts the scan. */
    int load_all(Store& store);

    /** \brief Optional db-worker gate: when set, plugin `storage.*` calls run
     *  on this pool (Store is single-connection, db-worker only). Without it
     *  the calls run inline -- fine for single-threaded tests. */
    void use_db(BS::thread_pool<>* db);

    /** \brief ABI call. Dispatches on the manifest runtime; envelope, health
     *  bookkeeping and response shape are the runtime-agnostic core. Returns
     *  the response as JSON text:
     *  {"ok":true,"data":...} or {"ok":false,"error":"..."}. */
    std::string call(const std::string& id, const std::string& method, const std::string& params_json);

    /** \brief True when id is an enrichment source (capability `enrichment`). */
    [[nodiscard]] bool is_enrichment(const std::string& id) const;

    /** \brief True when a runtime for this id is loaded in this process. Not
     *  the same as "registered": enrichment sources load without a registry
     *  row, so an unregistered id is only an orphan when it is also unloaded
     *  (library-ownership D5). */
    [[nodiscard]] bool loaded(const std::string& id) const;

    /** \brief Enrichment call (task 1.3): kind ∈ `detail` | `covers`. Gates
     *  on the plugin's `enrichment` capability, routes through the shared
     *  `call` path (same envelope, health, proxy, cookie handling), and
     *  returns `{"ok":true,"data":...}` with a validated data object or
     *  `{"ok":false,"error":...}`. Never writes to the Store. */
    std::string enrich(const std::string& id, const std::string& title, const std::string& kind);

    /** \brief Loaded enrichment sources (id + display name), for the detail-page picker. */
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> enrichment_sources() const;

    /** \brief Loaded enrichment sources with full display info (name, version,
     *  runtime, caps, website, last-call health), rendered identically to scraper
     *  plugin rows on the /plugins page. Never in the Store registry. */
    struct EnrichmentRow {
        std::string id, name, version, runtime, caps, website;
        bool ok{true};
        std::string error;
        std::int64_t checked_at{};
    };
    [[nodiscard]] std::vector<EnrichmentRow> enrichment_rows() const;

    /** \brief Website URL from the plugin manifest; empty when unknown id or absent. */
    [[nodiscard]] std::string website(const std::string& id) const;

    /** \brief Referer for this plugin's image fetches: the manifest
     *  `image_referer` override when set, else the origin of `website`.
     *  Empty on unknown id / nothing to derive (js-image-referer-gap). */
    [[nodiscard]] std::string image_referer(const std::string& id) const;

    /** \brief Referer chosen from the image URL's own domain: when a registered
     *  plugin's website/image_referer shares the URL's site (subdomains count),
     *  use that plugin's referer instead of the title plugin's. This is what
     *  keeps cross-site enrichment covers off MangaDex's hotlink placeholder.
     *  Falls back to `image_referer(fallback_id)` when no site matches. */
    [[nodiscard]] std::string image_referer_for_url(const std::string& url, const std::string& fallback_id) const;

    /** \brief Manifest image-fetch knobs for one plugin: the wreq profile pin
     *  (empty = engine default) and the UA to echo. CF binds cf_clearance to
     *  the UA that solved the challenge, so a jar-fed image fetch echoes it. */
    struct ImageFetch {
        std::string profile, ua;
        int concurrency{1}; // per-host in-flight fetch limit (manifest image_concurrency)
    };
    [[nodiscard]] ImageFetch image_fetch(const std::string& id) const;

    /** \brief Manifest `cache_ttl` override for one api_cache method, in
     *  seconds; 0 when absent (host per-method default applies). For sites
     *  whose responses carry short-lived signed tokens (comico `d=`). */
    [[nodiscard]] std::int64_t cache_ttl_seconds(const std::string& id, const std::string& method) const;

    /** \brief Last-call outcome for id; ok-when-unknown when never called. */
    [[nodiscard]] CallHealth health(const std::string& id) const;

    /** \brief Swap the live default profile (task 1.2); the config route
     *  calls this after a successful save. */
    void set_default_profile(std::string profile);

    /** \brief Current live default profile (plugin.fetch_profile). */
    [[nodiscard]] std::string default_profile() const;

    /** \brief Logo file path for id; empty when the plugin (or its logo) is
     *  absent. */
    [[nodiscard]] std::string logo_path(const std::string& id) const;

private:
    struct Impl; // fwd decl inside Host: defined as plugin::Host::Impl in plugin.cpp
    Config conf_;
    std::unique_ptr<Impl> impl_;
};

} // namespace plugin
