#pragma once

/** \file store.hpp
 *  \brief The only SQL in the program lives in this class; callers get
 *  methods, never statement text (sqlite_orm vendored, Pimpl-hidden).
 *
 *  ponytail: sqlite_orm is not thread-safe; all calls must come from the db
 *  worker. */
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct Plugin {
    std::int64_t id{};
    std::string name;
    int saved{}; // saved_manga rows for this plugin (library sidebar count)
    std::string plugin_id; // stable plugin key (folder id); empty for seed rows
    std::string version;
    bool enabled{true};
    std::string runtime; // lua/js/wasm; empty for legacy rows
    std::string caps;    // comma-separated capability list
};

/** Last-good / fresh read model for plugin API responses: payload is JSONB
 *  binary (jsonb()/json()), one row per (plugin_id, query_hash). */
struct ApiCacheRow {
    std::string params_json; // canonical params, for debugging/inspection
    std::string payload;     // envelope JSON, decoded via json(payload)
    std::int64_t fetched_at{};
    std::int64_t ttl_s{};
};

/** Per-manga state bitfield on saved_manga.status_flags (single INTEGER
 *  column; the raw value is what clients gate on). Bits 7+ stay free: a new
 *  plugin status costs one bit, not a migration. */
enum class StatusFlag : std::uint8_t {
    kNew = 1U << 0U,       // is_new: refresh observed chapter growth beyond stored total_ch
    kDone = 1U << 1U,      // is_done: total_ch > 0 and read_ch >= total_ch
    kOngoing = 1U << 2U,   // category: source status folds "ongoing"
    kHiatus = 1U << 3U,    // category: source status folds "hiatus"
    kCanceled = 1U << 4U,  // category: source status folds "canceled"/"cancelled"
    kCompleted = 1U << 5U, // category: source status folds "completed"
    kDim = 1U << 6U,       // is_dim: user toggled dim+blur on the entry
    kUpcoming = 1U << 7U,  // category: source status folds "upcoming"
};

/** Per-chapter state bitfield on chapters.flags (chapter-state D1; same
 *  pattern as StatusFlag). Bits 2+ stay free: a new state costs one bit.
 *  bit1 doubles as the reader-skip flag (legacy host/skip keys); a row-hide
 *  UI would take the next free bit, not this one. */
enum class ChapterFlag : std::uint8_t {
    kRead = 1U << 0U, // explicit/derived read mark
    kSkip = 1U << 1U, // reader window skips the chapter (legacy "hidden")
};

/** Reserved plugin_state rows for host bookkeeping: the position key and
 *  per-pair detail flags. Legacy per-chapter shadows (host/skip|read|total)
 *  are gone -- chapters.flags/read_max on the master pair carry all of it. */
inline constexpr const char* kStateHost = "host";
inline constexpr const char* kChaptersFpPrefix = "host/chapters_fp/"; // store-contention C3 seed fingerprint

/** One parsed chapter identity for chapters_upsert (chapter-store): the
 *  plugin-emitted view of a chapter, flags-free (the store preserves them). */
struct ChapterSeed {
    std::string chapter_id;
    double number{};
    std::string title;
    std::string url;        // source href; '' when the envelope omits it
    std::string release_at; // verbatim: epoch seconds, ISO date text, or ''
    int flags{};            // read/hidden bits; 0 on seeds -- the store keeps them
    std::string sort_key{}; // plugin-determined display/sort key; '' => host falls back to number+chapter_id
};

/** One user-saved manga (library-save): denormalized name/cover so the grid
 *  never calls plugins at render; keyed unique on (plugin, slug). */
struct SavedManga {
    std::string plugin;
    std::string slug;
    std::string name;
    std::string cover;             // remote uploads URL as served by the plugin
    std::int64_t added_at{};       // unix seconds; stamped by the store on upsert
    std::string status{"ongoing"}; // plugin source envelope, verbatim; unknown values stored as-is
    int total_ch{};                // chapters reported by the source envelope; 0 = unknown
    int read_ch{};                 // chapters fully read at the last rollup
    std::int64_t last_read_at{};   // reader position timestamp; 0 = never opened
    std::int64_t updated_at{};     // unix seconds of last envelope-derived change; 0 = never synced
    std::string synopsis;          // plugin-source detail envelope synopsis (or 'description'; NOT enrichment)
    std::string alt_titles;        // plugin-source detail envelope alt titles, JSON array verbatim
    int dup_group{};               // 0 = unique; recomputed from FTS5 + Dice similarity (library-dedup 2.2)
    int status_flags{}; // StatusFlag bitfield: bit0=is_new, bit1=is_done, bit2-5=one-hot
                                   // category (ongoing/hiatus/canceled/completed), bit6=is_dim
    // manga-detail-table: materialized display detail (resolved envelope);
    // empty = not materialized yet (next open resolves)
    std::string authors;          // JSON array verbatim
    std::string artists;          // JSON array verbatim
    std::string tags;             // merged list the page renders, JSON array verbatim
    std::string synopsis_display; // resolved display synopsis; '' falls back to source synopsis
    int pinned{};                 // library-pin: 1 = rendered into the grid's Pinned section
};

/** \brief manga-detail-table D3 predicate: the row carries materialized display
 *  detail. Empty everywhere reads as "not materialized yet" (cold miss resolves
 *  + materializes on the next open). */
inline bool saved_has_detail(const SavedManga& s) {
    return !s.authors.empty() || !s.artists.empty() || !s.tags.empty() || !s.synopsis_display.empty();
}

/** Last-read position of one manga (reader-page): resume point + continue
 *  hint. Keyed by (plugin, slug). */
struct ReaderPosition {
    std::string plugin;
    std::string slug;
    std::string chapter_id;
    double chapter_number{};   // denormalized: the hint shows it without a plugin call
    int page{1};               // 1-based
    std::string mode;          // reading mode; empty = unset
    std::string direction;     // ltr | rtl; empty = unset
    std::string zoom;          // fit-h | fit-w | 1:1; empty = unset
    std::int64_t updated_at{}; // unix seconds; stamped by the store on write
};

/** Auto-update attempt record: one row per (plugin, slug), written by both
 *  the scheduler and the manual refresh path. */
struct UpdateAttempt {
    std::string plugin;
    std::string slug;
    std::int64_t last_attempt_at{}; // unix seconds
    std::string outcome;            // ok|error|skipped
    std::string error;              // short error text; '' on success
    int consecutive_errors{};
    std::int64_t backoff_until{}; // 0 = not backed off
};

struct StoreImpl;

/** \brief Upstream state of a pair's plugin, derived from the registry
 *  (library-ownership D5) — never stored: live = registered+enabled, offline =
 *  registered+disabled, orphan = no plugin row. */
enum class Upstream : std::int8_t { live, offline, orphan };

namespace store_detail {
struct EphemPair;
}

class Store {
public:
    explicit Store(const std::string& path);
    ~Store();

    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;

    std::vector<Plugin> plugins();
    /** \brief Registry state machine for a saved pair's plugin (D5/D7):
     *  live = registered+enabled, offline = disabled, orphan = no row. An
     *  empty legacy id counts as live (seed rows carry no id to gate on). */
    [[nodiscard]] Upstream plugin_upstream(const std::string& plugin_id) const;
    /** \brief Saved pairs whose plugin id is not registered (the orphans). */
    std::vector<std::pair<std::string, std::string>> orphan_list();
    /** \brief Per-pair host fields, routed saved-column/ephemeral (D10). */
    void pair_novel_set(const std::string& plugin, const std::string& slug, bool on);
    std::optional<bool> pair_novel_get(const std::string& plugin, const std::string& slug);
    void pair_detail_url_set(const std::string& plugin, const std::string& slug, const std::string& url);
    std::string pair_detail_url_get(const std::string& plugin, const std::string& slug);
    void pair_chapters_fp_set(const std::string& plugin, const std::string& slug, const std::string& fp);
    std::string pair_chapters_fp_get(const std::string& plugin, const std::string& slug);
    /** \brief Register/upsert a discovered plugin keyed by its stable id. */
    void upsert_plugin(const std::string& id, const std::string& name, const std::string& version,
                       const std::string& capabilities, const std::string& runtime);
    void set_plugin_enabled(std::int64_t id, bool on);
    /** \brief Gate for call paths; absent row (unregistered id) counts as
     *  enabled. */
    bool plugin_enabled(const std::string& plugin_id);
    /** \brief plugin-lifecycle 2.1: folder-removal GC -- every registry id
     *  absent from keep_ids loses its child traces (title via the registry
     *  row, plugin_state, reader_positions, saved_manga, title_meta,
     *  update_attempts, api_cache) and its plugin row, one transaction per
     *  plugin. Returns the removed ids. */
    std::vector<std::string> plugin_prune_absent(const std::vector<std::string>& keep_ids);

    /** \brief Upsert one update_attempts row. Success (outcome=ok) resets
     *  consecutive_errors/backoff_until; errors increment the counter and set
     *  backoff_until = now + min(2^n, 72)h. */
    void upsert_update_attempt(const std::string& plugin, const std::string& slug, const std::string& outcome,
                               const std::string& error);
    /** \brief Auto-update batch pick: pinned saved_manga only, not backed
     *  off, per_plugin_limit rows per plugin (never-attempted first, then
     *  oldest last_attempt_at). */
    std::vector<UpdateAttempt> update_candidates(std::int64_t now, int per_plugin_limit);
    /** \brief Single attempt row; nullopt when never attempted. */
    std::optional<UpdateAttempt> update_attempt_get(const std::string& plugin, const std::string& slug);

    /** \brief Per-plugin key-value state (tokens etc.); survives restart.
     *  nullopt when absent. */
    std::optional<std::string> state_get(const std::string& plugin_id, const std::string& key);
    void state_set(const std::string& plugin_id, const std::string& key, const std::string& value);
    /** \brief Values '1' under \p key_prefix; returns the full keys. */
    std::vector<std::string> state_keys_value(const std::string& plugin_id, const std::string& key_prefix,
                                              const std::string& value);

    // --- chapter-store (chapter-state): identity rows + flag bitfield ---
    /** \brief Upsert parsed chapter identities keyed (plugin, slug,
     *  chapter_id); flags/updated history preserved on re-parse, updated_at
     *  restamped. First sight of an id inherits the legacy host/skip //
     *  host/read>=host/total state (D2: the parse that claims the id is the
     *  attribution; keys carry no manga identity). One transaction. Unchanged seed set (C3
     *  fingerprint in plugin_state) short-circuits to 0 writes. */
    int chapters_upsert(const std::string& plugin, const std::string& slug, const std::vector<ChapterSeed>& rows);
    /** \brief The pair's chapter rows in reading order (number asc), flags-free
     *  -- the source of the row-served chapters envelope. Empty when unparsed. */
    std::vector<ChapterSeed> chapters_list(const std::string& plugin, const std::string& slug);
    /** \brief Replace the page-url rows of one chapter (chapter-store D4):
     *  delete+insert in parse order, one transaction. */
    void chapter_pages_replace(const std::string& plugin, const std::string& slug, const std::string& chapter_id,
                               const std::vector<std::string>& urls);
    /** \brief flags = (flags | set) & ~clear over the selected rows; empty
     *  \p ids with \p all selects the whole manga. Returns chapter_id -> new
     *  flags for touched rows; absent ids are silently skipped. One transaction. */
    std::map<std::string, int> chapter_flags_apply(const std::string& plugin, const std::string& slug,
                                                   const std::vector<std::string>& ids, bool all, int set, int clear);
    /** \brief flags of one chapter; nullopt when the row does not exist. */
    std::optional<int> chapter_flags_get(const std::string& plugin, const std::string& slug,
                                         const std::string& chapter_id);
    /** \brief chapter_id -> flags for every row of the manga. */
    std::map<std::string, int> chapter_flags_list(const std::string& plugin, const std::string& slug);
    /** \brief chapter_id -> max page turned (master-held read progress, the
     *  former host/read shadow). Absent ids read 0 by omission. */
    std::map<std::string, int> chapter_read_max_list(const std::string& plugin, const std::string& slug);
    /** \brief Merge progress: read_max = max(read_max, page); the read bit
     *  flips host-side once it reaches the stored page count (chapter-store
     *  3.3/D5 -- last page turned == read). Returns the new max; 0 when the
     *  chapter row is absent. */
    int chapter_read_max_bump(const std::string& plugin, const std::string& slug, const std::string& chapter_id,
                              int page);
    /** rief Stored page-url count (completion threshold); 0 when unparsed. */
    int chapter_pages_count(const std::string& plugin, const std::string& slug, const std::string& chapter_id);
    /** \brief Page urls of one chapter in reading order (offline serve path).
     *  Empty when the chapter was never parsed; covers saved and ephemeral pairs. */
    std::vector<std::string> chapter_pages_urls(const std::string& plugin, const std::string& slug,
                                                const std::string& chapter_id);

    /** \brief Upsert the last-read position of one manga; updated_at is
     *  stamped here, any nonzero value in \p pos is ignored. */
    void position_set(const ReaderPosition& pos);
    /** \brief nullopt when the manga was never opened. */
    std::optional<ReaderPosition> position_get(const std::string& plugin, const std::string& slug);
    /** \brief Most recently updated position across all manga (the single-user
     *  "live anchor": skip-rerun resumes there). nullopt when none exists. */
    std::optional<ReaderPosition> position_last();

    /** \brief Read one api_cache row; nullopt when absent. ttl/fetched_at are
     *  returned raw — the caller decides fresh vs stale. */
    std::optional<ApiCacheRow> api_cache_get(const std::string& plugin_id, const std::string& query_hash);
    /** \brief Upsert an api_cache row; payload is stored as JSONB binary. */
    void api_cache_put(const std::string& plugin_id, const std::string& query_hash, const std::string& params_json,
                       const std::string& payload, std::int64_t fetched_at, std::int64_t ttl_s);
    /** \brief Drop cached envelopes; empty plugin_id clears every plugin.
     *  Returns the row count removed (-1 on sqlite failure). */
    int api_cache_clear(const std::string& plugin_id);

    /** \brief Maintenance ([backup] knobs): VACUUM the live db, then write a
     *  consistent snapshot <backup_dir>/library-<ts>.db via VACUUM INTO and
     *  prune the oldest library-*.db beyond \p keep. Returns the snapshot
     *  path; empty on failure (busy db / io) — caller just retries next tick. */
    std::string maintenance_vacuum_backup(const std::string& backup_dir, int keep);
    /** \brief hot-path-perf P3: age-based api_cache reaper -- deletes rows expired
     *  beyond the 7d stale-serve grace (fetched_at + ttl_s < now-7d); returns the
     *  deleted count so the tick can log it. */
    std::size_t cache_prune_expired();

    /** \brief Envelope-derived stat update (status, total_ch, status_flags, updated_at). Empty
     * status leaves the stored status (and its category bits) alone; a negative total_ch keeps
     * the stored count (envelope absent). Only changed fields bump updated_at. */
    void saved_stats_update(const std::string& plugin, const std::string& slug, const std::string& status,
                            int total_ch);
    /** \brief Library-dedup 2.2: FTS5 candidate + Dice similarity clustering; writes dup_group for ALL saved rows in
     * one txn. No-op (all 0) when FTS5 unavailable or library tiny. */
    void recompute_dup_groups();
    /** \brief store-contention C1: mark the dedup cache stale; the scheduler tick
     *  coalesces the recluster so browse bursts pay once per tick, not per open. */
    void mark_dup_dirty();
    /** \brief Atomic take of the dirty flag; true => caller must run recompute_dup_groups. */
    bool take_dup_dirty();
    /** \brief Envelope-derived dedup signals (library-dedup 1.2): synopsis (or 'description' fallback) + alt_titles
     * JSON array, verbatim. Empty args = leave untouched. */
    void saved_signal_update(const std::string& plugin, const std::string& slug, const std::string& synopsis,
                             const std::string& alt_titles_json);
    /** \brief Rollup of fully-read chapters + last-read timestamp (0 = leave untouched). */
    void saved_read_rollup(const std::string& plugin, const std::string& slug, int read_ch, std::int64_t last_read_at);
    /** \brief Reader touch: stamp last_read_at=now, clear status_flags bit0 only. */
    void saved_clear_update(const std::string& plugin, const std::string& slug);

    /** \brief Upsert/unsave one saved manga; the saved list is the Library
     *  grid. added_at is stamped here on save (insert refreshes it). */
    void save_manga(const SavedManga& m);
    void unsave_manga(const std::string& plugin, const std::string& slug);
    std::vector<SavedManga> saved_list(); // added_at desc
    std::optional<SavedManga> saved_get(const std::string& plugin, const std::string& slug);
    void saved_set_pinned(const std::string& plugin, const std::string& slug, bool pinned);
    /** \brief Dim+blur toggle: sets or clears status_flags bit6 on the row; no-op when the
     *  manga is not saved (unsaved entries have no row to hold the bit). */
    void saved_dim_update(const std::string& plugin, const std::string& slug, bool on);
    /** \brief (plugin, slug) pairs with status_flags bit6 set (the dimmed covers). */
    std::vector<std::pair<std::string, std::string>> saved_dim_list();
    /** \brief manga-detail-table: persist the resolved display detail on the saved row
     *  (authors/artists/tags JSON arrays + display synopsis; name refreshed too). No-op
     *  (returns false) when the row is absent or nothing changed; the dedup signals
     *  synopsis/alt_titles are never touched here (design D4).
     *  hot-path-perf P4/D4: payload struct with designated init instead of the former
     *  8-positional-string signature (whose 7->8 growth already cost one mass sweep). */
    struct SavedDetailPut {
        std::string plugin;
        std::string slug;
        std::string name;
        std::string authors;          // JSON array
        std::string artists;          // JSON array
        std::string tags;             // JSON array
        std::string synopsis_display;
        std::string cover;            // empty = keep the saved cover
    };
    bool saved_detail_put(const SavedDetailPut& in);
    /** \brief manga-detail-table reset (design D6): clear the materialized display fields so
     *  the next open re-resolves them. No-op when the row is absent. */
    void saved_detail_clear(const std::string& plugin, const std::string& slug);

    /** \brief library-migrate: the target identity + envelope-derived fields for
     *  migrate_source. Empty name/cover/status keep the stored ones. */
    struct MigrateTarget {
        std::string name;
        std::string cover;
        std::string status;
        int total_ch{}; // chapters the target serves (seed count); read_ch recomputed
    };
    /** \brief Repoint the saved entry (old_plugin, old_slug) at (new_plugin,
     *  new_slug) in one transaction: saved row rekeyed (added_at/pinned/signals
     *  ride), old-pair chapters+pages+reader position+update attempts dropped,
     *  title_meta moved (chosen state survives), read chapters carried by
     *  number boundary (chapter_number <= max read) onto the target rows that
     *  chapters_upsert materialized before this call. FTS reindexed after
     *  commit. false when the source row is absent, the target is already
     *  saved, or the pair is degenerate. */
    bool migrate_source(const std::string& old_plugin, const std::string& old_slug,
                        const std::string& new_plugin, const std::string& new_slug, const MigrateTarget& to);

    /** \brief One enrichment row for a saved manga; fetched/chosen are raw JSON text. */
    struct TitleMetaRow {
        std::string plugin;
        std::string slug;
        std::string fetched; // JSON array, one entry per source; never expires
        std::string chosen;  // JSON object {title?, synopsis?, artist?, author?, cover?, tags_add[], tags_hidden[]}
        std::int64_t fetched_at{}; // last fetch watermark (unix seconds)
    };

    /** \brief nullopt when the manga never fetched; corrupt JSON reads as nullopt too (2.3). */
    std::optional<TitleMetaRow> title_meta_get(const std::string& plugin, const std::string& slug);
    /** \brief hot-path-perf P1/D1: batched overlay read for the library grid -- rows for
     *  the (plugin, slug) keys that exist, absent/corrupt ones skipped; parity with
     *  title_meta_get in a single OpTrace scope instead of 2N mutexed queries. */
    std::map<std::pair<std::string, std::string>, TitleMetaRow> title_meta_get_many(
        const std::vector<std::pair<std::string, std::string>>& keys);
    void title_meta_put_fetched(const std::string& plugin, const std::string& slug, const std::string& fetched_json,
                                std::int64_t fetched_at);
    void title_meta_put_chosen(const std::string& plugin, const std::string& slug, const std::string& chosen_json);
    void title_meta_reset_cover(const std::string& plugin, const std::string& slug);
    void title_meta_reset_detail(const std::string& plugin, const std::string& slug);

private:
    /** \brief True when the pair has a saved_manga row: the routing switch
     *  for every pair-keyed store method (D2). */
    bool saved_exists(const std::string& plugin, const std::string& slug);
    /** \brief Ephemeral pair accessors (library-ownership D1). The pointer is
     *  null when absent; the reference creates the entry and touches the LRU.
     *  Both must be called under the OpTrace mutex (all store methods hold it). */
    store_detail::EphemPair* ephem_find(const std::string& plugin, const std::string& slug);
    store_detail::EphemPair& ephem_create(const std::string& plugin, const std::string& slug);
    void ephem_erase(const std::string& plugin, const std::string& slug);
    /** \brief Copy an ephemeral pair into SQL rows (chapters/pages/meta/position
     *  + host columns). Caller owns the transaction semantics: promote wraps it
     *  in its own; migrate stages inside its own txn then discards on success. */
    void ephem_copy_into(const std::string& plugin, const std::string& slug);
    /** \brief Copy + erase in one txn (save_manga calls this after the row upsert). */
    void ephem_promote(const std::string& plugin, const std::string& slug);

    std::unique_ptr<StoreImpl> impl_;
};
