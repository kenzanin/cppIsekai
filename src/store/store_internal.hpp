#pragma once
/** \file store_internal.hpp
 *  \brief Storage entities + Impl plumbing shared by the store TUs.
 */
#include "store.hpp"
#include "store_busy.hpp"
#include "store_ops.hpp"

#include <algorithm>
#include <atomic>
#include <list>
#include <map>
#include <memory>
#include <sqlite3.h>
#include <string>
#include <string_view>
#include <sqlite_orm/sqlite_orm.h>
/** One-shot saved_manga column migration (store_core_migrate.cpp). */
void migrate_saved_manga(const std::string& path);

namespace store_detail {
using namespace sqlite_orm;

struct PluginEntity {
    std::int64_t id = 0;
    std::string name;
    std::string plugin_id; // stable plugin key; '' for the seed rows
    std::string version;
    std::string capabilities;
    int enabled = 1;
    std::string runtime;
};

struct StateEntity {
    std::string plugin_id; // plugin folder id, not plugin.id FK
    std::string key;
    std::string value;
};

struct ReaderPositionEntity {
    std::string plugin; // composite PK with slug: one row per manga
    std::string slug;
    std::string chapter_id;
    double chapter_number{};
    int page{};
    std::string mode;
    std::string direction;
    std::string zoom;
    std::int64_t updated_at{};
};

struct SavedMangaEntity {
    std::string plugin; // composite PK with slug: one row per saved manga
    std::string slug;
    std::string name;
    std::string cover;
    std::int64_t added_at{};
    std::string status;          // ongoing|hiatus|complete|canceled (plugin source; stored verbatim)
    int total_ch{};              // chapters reported by the source envelope; 0 = unknown
    int read_ch{};               // chapters fully read (host/read >= pages) at last rollup
    std::int64_t last_read_at{}; // reader position POST timestamp; 0 = never opened
    std::int64_t updated_at{};   // unix seconds of last envelope-derived change; 0 = never synced
    std::string synopsis;        // plugin-source detail envelope synopsis (NOT enrichment)
    std::string alt_titles;      // plugin-source detail envelope alt titles, JSON array verbatim
    int dup_group{};             // 0 = unique; elsewhere groups same work (recomputed, never trusted across boots)
    int status_flags{};          // bit0=1 is_new, bit1=2 is_done, bit2=4 ongoing, bit3=8 hiatus,
                                 // bit4=16 canceled, bit5=32 completed, bit6=64 is_dim
    // manga-detail-table: materialized DISPLAY detail (resolved envelope; the
    // source synopsis/alt_titles above keep feeding dedup clustering)
    std::string authors;         // JSON array verbatim
    std::string artists;         // JSON array verbatim
    std::string tags;            // merged list the page renders (hidden filtered), JSON array verbatim
    std::string synopsis_display; // resolved display synopsis; '' = fall back to source synopsis
    int pinned{};                // library-pin: 1 = grid Pinned section
    // library-ownership 4.1: per-pair host fields, formerly plugin_state keys
    std::string chapters_fp; // store-contention C3 seed fingerprint
    int novel{};             // source medium is novel/text
    std::string detail_url;  // source detail href
};

struct TitleMetaEntity {
    std::string plugin; // composite PK with slug: one row per saved manga
    std::string slug;
    std::string fetched;       // JSON array: [{source, fetched_at, data}]; never expires
    std::string chosen;        // JSON object: {title?, synopsis?, artist?, author?, cover?, tags_add[], tags_hidden[]}
    std::int64_t fetched_at{}; // last fetch watermark (unix seconds)
};

struct ChapterEntity {
    std::string plugin;        // composite PK with slug+chapter_id
    std::string slug;
    std::string chapter_id;    // plugin's own id: stable across retcon/dup/renumber
    double number{};           // plugin-emitted; display/sort only, never identity
    std::string title;
    std::string url;           // source href, verbatim; '' when the envelope omits it
    std::string release_at;    // verbatim epoch/ISO text; '' on legacy rows
    int flags{};               // ChapterFlag bitfield (chapter-state D1)
    int read_max{};            // max page turned; master-held read progress
    std::int64_t updated_at{}; // unix seconds; stamped by the store on write
    std::string sort_key{};    // plugin-determined display/sort key; '' => host falls back to number+chapter_id
};

struct ChapterPageEntity {
    std::string plugin;     // composite PK with slug/chapter_id/idx
    std::string slug;
    std::string chapter_id;
    int idx{};              // 0-based reading order
    std::string url;        // source image URL; cache FILES stay fs-derived (D4)
};

struct UpdateAttemptsEntity {
    std::string plugin; // composite PK with slug: one row per manga
    std::string slug;
    std::int64_t last_attempt_at{}; // unix seconds
    std::string outcome;            // ok|error|skipped
    std::string error;              // short plugin/host error text; '' on success
    int consecutive_errors{};       // backoff curve input
    std::int64_t backoff_until{};   // 0 = no backoff
};

struct ApiCacheEntity {
    std::string plugin_id; // composite PK with query_hash
    std::string query_hash;
    std::string params_json;
    std::int64_t fetched_at{};
    std::int64_t ttl_s{};
    // payload deliberately NOT mapped here: sqlite_orm has no JSONB column;
    // the JSONB blob is written/read through the store's raw connection.
};

inline auto create_storage(const std::string& path) {
    return make_storage(
        path,
        make_table("plugin", make_column("id", &PluginEntity::id, primary_key().autoincrement()),
                   make_column("name", &PluginEntity::name, unique()),
                   make_column("plugin_id", &PluginEntity::plugin_id), make_column("version", &PluginEntity::version),
                   make_column("capabilities", &PluginEntity::capabilities),
                   make_column("enabled", &PluginEntity::enabled, default_value(1)),
                   make_column("runtime", &PluginEntity::runtime)),
        make_table("plugin_state", make_column("plugin_id", &StateEntity::plugin_id),
                   make_column("key", &StateEntity::key), make_column("value", &StateEntity::value),
                   primary_key(&StateEntity::plugin_id, &StateEntity::key)),
        make_table("reader_positions", make_column("plugin", &ReaderPositionEntity::plugin),
                   make_column("slug", &ReaderPositionEntity::slug),
                   make_column("chapter_id", &ReaderPositionEntity::chapter_id),
                   make_column("chapter_number", &ReaderPositionEntity::chapter_number),
                   make_column("page", &ReaderPositionEntity::page), make_column("mode", &ReaderPositionEntity::mode),
                   make_column("direction", &ReaderPositionEntity::direction),
                   make_column("zoom", &ReaderPositionEntity::zoom, default_value("")),
                   make_column("updated_at", &ReaderPositionEntity::updated_at),
                   primary_key(&ReaderPositionEntity::plugin, &ReaderPositionEntity::slug)),
        make_table("saved_manga", make_column("plugin", &SavedMangaEntity::plugin),
                   make_column("slug", &SavedMangaEntity::slug), make_column("name", &SavedMangaEntity::name),
                   make_column("cover", &SavedMangaEntity::cover), make_column("added_at", &SavedMangaEntity::added_at),
                   make_column("status", &SavedMangaEntity::status, default_value("ongoing")),
                   make_column("total_ch", &SavedMangaEntity::total_ch, default_value(0)),
                   make_column("read_ch", &SavedMangaEntity::read_ch, default_value(0)),
                   make_column("last_read_at", &SavedMangaEntity::last_read_at, default_value(0)),
                   make_column("updated_at", &SavedMangaEntity::updated_at, default_value(0)),
                   make_column("synopsis", &SavedMangaEntity::synopsis, default_value("")),
                   make_column("alt_titles", &SavedMangaEntity::alt_titles, default_value("")),
                   make_column("dup_group", &SavedMangaEntity::dup_group, default_value(0)),
                   make_column("status_flags", &SavedMangaEntity::status_flags, default_value(0)),
                   make_column("authors", &SavedMangaEntity::authors, default_value("")),
                   make_column("artists", &SavedMangaEntity::artists, default_value("")),
                   make_column("tags", &SavedMangaEntity::tags, default_value("")),
                   make_column("synopsis_display", &SavedMangaEntity::synopsis_display, default_value("")),
                   make_column("pinned", &SavedMangaEntity::pinned, default_value(0)),
                   make_column("chapters_fp", &SavedMangaEntity::chapters_fp, default_value("")),
                   make_column("novel", &SavedMangaEntity::novel, default_value(0)),
                   make_column("detail_url", &SavedMangaEntity::detail_url, default_value("")),
                   primary_key(&SavedMangaEntity::plugin, &SavedMangaEntity::slug)),
        make_table("title_meta", make_column("plugin", &TitleMetaEntity::plugin),
                   make_column("slug", &TitleMetaEntity::slug), make_column("fetched", &TitleMetaEntity::fetched),
                   make_column("chosen", &TitleMetaEntity::chosen),
                   make_column("fetched_at", &TitleMetaEntity::fetched_at),
                   primary_key(&TitleMetaEntity::plugin, &TitleMetaEntity::slug)),
        make_table("update_attempts", make_column("plugin", &UpdateAttemptsEntity::plugin),
                   make_column("slug", &UpdateAttemptsEntity::slug),
                   make_column("last_attempt_at", &UpdateAttemptsEntity::last_attempt_at, default_value(0)),
                   make_column("outcome", &UpdateAttemptsEntity::outcome, default_value("")),
                   make_column("error", &UpdateAttemptsEntity::error, default_value("")),
                   make_column("consecutive_errors", &UpdateAttemptsEntity::consecutive_errors, default_value(0)),
                   make_column("backoff_until", &UpdateAttemptsEntity::backoff_until, default_value(0)),
                   primary_key(&UpdateAttemptsEntity::plugin, &UpdateAttemptsEntity::slug)),
        make_table("chapter_pages", make_column("plugin", &ChapterPageEntity::plugin),
                   make_column("slug", &ChapterPageEntity::slug),
                   make_column("chapter_id", &ChapterPageEntity::chapter_id),
                   make_column("idx", &ChapterPageEntity::idx), make_column("url", &ChapterPageEntity::url),
                   primary_key(&ChapterPageEntity::plugin, &ChapterPageEntity::slug, &ChapterPageEntity::chapter_id,
                               &ChapterPageEntity::idx)),
        make_table("chapters", make_column("plugin", &ChapterEntity::plugin),
                   make_column("slug", &ChapterEntity::slug), make_column("chapter_id", &ChapterEntity::chapter_id),
                   make_column("number", &ChapterEntity::number), make_column("title", &ChapterEntity::title),
                   make_column("url", &ChapterEntity::url), make_column("release_at", &ChapterEntity::release_at, default_value("")),
                   make_column("flags", &ChapterEntity::flags, default_value(0)),
                   make_column("read_max", &ChapterEntity::read_max, default_value(0)),
                   make_column("updated_at", &ChapterEntity::updated_at, default_value(0)),
                   make_column("sort_key", &ChapterEntity::sort_key, default_value("")),
                   primary_key(&ChapterEntity::plugin, &ChapterEntity::slug, &ChapterEntity::chapter_id)),
        make_table("api_cache", make_column("plugin_id", &ApiCacheEntity::plugin_id),
                   make_column("query_hash", &ApiCacheEntity::query_hash),
                   make_column("params_json", &ApiCacheEntity::params_json),
                   make_column("fetched_at", &ApiCacheEntity::fetched_at), make_column("ttl_s", &ApiCacheEntity::ttl_s),
                   primary_key(&ApiCacheEntity::plugin_id, &ApiCacheEntity::query_hash)));
}

using StorageType = decltype(create_storage(""));

} // namespace store_detail

// --- library-ownership D1: ephemeral browse store -------------------------------------------
// One unsaved pair's state. Lives only in this process: a pair with no
// saved_manga row writes nothing to SQLite, so browse data cannot orphan.
// Lives in store_detail beside the row shapes it mirrors.
namespace store_detail {

struct EphemChapter {
    std::string chapter_id;
    double number{};
    std::string title;
    std::string url;
    std::string release_at;
    int flags{};    // ChapterFlag bitfield
    int read_max{}; // max page turned (master-column shadow, library-ownership 4.1)
    std::map<int, std::string> pages; // idx -> url, reading order
    std::int64_t updated_at{};
    std::string sort_key{}; // plugin-determined display/sort key; '' => host falls back to number+chapter_id
};

struct EphemPair {
    std::map<std::string, EphemChapter> chapters; // chapter_id -> row
    std::optional<ReaderPositionEntity> position;
    std::optional<TitleMetaEntity> meta;
    bool novel{};
    std::string detail_url;
    std::string chapters_fp; // store-contention C3 seed fingerprint shadow
    std::uint64_t touched{}; // LRU clock
};

} // namespace store_detail

/// Pair cap: browse titles are cheap (~KB) but must stay bounded. 128 recent
/// pairs ≈ a long browsing session; ponytail: raise when eviction bites.
inline constexpr std::size_t kEphemeralMaxPairs = 128;

struct StoreImpl {
    std::string path; // kept for the raw api_cache JSONB connection
    store_detail::StorageType storage;
    bool fts5_ok = false; // library-dedup 1.3: false when the amalgamation lacks FTS5 (dedup disabled)
    std::atomic<bool> dup_dirty{true}; // store-contention C1: first tick reclusters

    /// One long-lived raw handle for the api_cache JSONB ops (sqlite_orm has no
    /// JSONB mapping): sqlite3_open+close costs ~0.4 ms and api_cache_get fires
    /// on every plugin call, so open once and keep it. Safe to share because
    /// every caller is an OpTrace op that holds raw_db_mutex; open/close happen
    /// under the same serialization. A dead handle is dropped and reopened.
    mutable sqlite3* raw = nullptr;

    sqlite3* raw_db() const {
        if (raw != nullptr) {
            return raw;
        }
        if (sqlite3_open(path.c_str(), &raw) != SQLITE_OK) {
            if (raw != nullptr) {
                sqlite3_close(raw);
                raw = nullptr;
            }
            return nullptr;
        }
        store_detail::attach_busy(raw);
        return raw;
    }

    ~StoreImpl() {
        if (raw != nullptr) {
            sqlite3_close(raw);
        }
    }

    std::map<std::pair<std::string, std::string>, store_detail::EphemPair> ephem;
    std::list<std::pair<std::string, std::string>> ephem_lru; // front = most recent
    std::uint64_t ephem_tick{};

    /// Mark a pair recently-used; evict the oldest beyond the cap.
    void ephem_touch(const std::pair<std::string, std::string>& key) {
        ephem_lru.remove(key);
        ephem_lru.push_front(key);
        if (const auto it = ephem.find(key); it != ephem.end()) {
            it->second.touched = ++ephem_tick;
        }
        while (ephem_lru.size() > kEphemeralMaxPairs) {
            const auto victim = ephem_lru.back();
            ephem_lru.pop_back();
            ephem.erase(victim);
        }
    }

    explicit StoreImpl(std::string p) : path(std::move(p)), storage(store_detail::create_storage(path)) {}
};

// library-dedup FTS maintenance (defined in store_dedup.cc): the saved writers
// call these whenever an indexed column (name/alt_titles/synopsis) changes.
namespace store_detail {
void fts_sync(StoreImpl& impl, const std::string& plugin, const std::string& slug, const std::string& name,
              const std::string& alt_titles, const std::string& synopsis);
void fts_delete(StoreImpl& impl, const std::string& plugin, const std::string& slug);
} // namespace store_detail

// saved-row bitfield composition, shared by the writers (store_saved.cc + the
// library-migrate path). The dim bit is owned by the toggle path and always
// survives; an empty incoming status derives the category from the stored one.
namespace store_detail {
inline unsigned status_category_mask(std::string_view status) {
    std::string low(status);
    std::ranges::transform(low, low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (low == "ongoing") {
        return static_cast<unsigned>(std::to_underlying(StatusFlag::kOngoing));
    }
    if (low == "hiatus") {
        return static_cast<unsigned>(std::to_underlying(StatusFlag::kHiatus));
    }
    if (low == "canceled" || low == "cancelled") {
        return static_cast<unsigned>(std::to_underlying(StatusFlag::kCanceled));
    }
    if (low == "completed") {
        return static_cast<unsigned>(std::to_underlying(StatusFlag::kCompleted));
    }
    if (low == "upcoming" || low.find("upcoming") != std::string::npos) {
        return static_cast<unsigned>(std::to_underlying(StatusFlag::kUpcoming));
    }
    return 0;
}

inline bool has_flag(int flags, auto bit) {
    return (static_cast<unsigned>(flags) & static_cast<unsigned>(bit)) != 0;
}

inline int flags_apply(int flags, int set, int clear) {
    return static_cast<int>((static_cast<unsigned>(flags) | static_cast<unsigned>(set)) & ~static_cast<unsigned>(clear));
}

inline int flags_or(int flags, auto bit) {
    return static_cast<int>(static_cast<unsigned>(flags) | static_cast<unsigned>(bit));
}

inline int compose_flags(const SavedMangaEntity& e, const std::string& status, bool is_new) {
    const unsigned cat = status_category_mask(status.empty() ? e.status : status);
    const bool done = e.total_ch > 0 && e.read_ch >= e.total_ch;
    const unsigned new_bit = (is_new && !done) ? static_cast<unsigned>(std::to_underlying(StatusFlag::kNew)) : 0U;
    const unsigned dim = static_cast<unsigned>(e.status_flags) & static_cast<unsigned>(std::to_underlying(StatusFlag::kDim));
    return static_cast<int>(cat | (done ? static_cast<unsigned>(std::to_underlying(StatusFlag::kDone)) : 0U) | new_bit | dim);
}
} // namespace store_detail
