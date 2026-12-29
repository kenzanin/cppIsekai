#pragma once

#include "app_state.hpp"

#include "core/cache/chapter_key.hpp"
#include "view_detail_chapters.hpp"
#include "view_detail_enrich_data.hpp"
#include "view_detail_enrich_json.hpp"
#include "view_detail_enrich_merge.hpp"
#include "view_detail_requests.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief Manga detail and chapter list view backed by /api/detail, /api/chapters, /api/refresh, /export/cbz,
 *        /api/library/pin, /api/library/remove, /chapter/{flags,<id>/skip}, and /api/enrichment.
 */
class DetailView {
public:
    /**
     * \brief Render the detail header, metadata card, chapter filter bar, and chapter table.
     */
    void render(AppState& state);

    /**
     * \brief Drain finished background work into shared state. Call once per frame,
     *        not only while Detail is on screen: a user who leaves Detail mid-flight
     *        must still see the migration banner drop (REQ-DGUI-33).
     * \return true when it navigated away to Library (the caller stops rendering).
     */
    bool sync(AppState& state);

private:
    void load_manga(const HttpClient& client, const SelectedManga& target, std::uint64_t gen);
    void refresh_manga(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    void clear_image_cache(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    // `chapter_slug` empty exports the whole manga; "chNNN" exports one chapter.
    void export_cbz(const HttpClient& client, const std::string& plugin, const std::string& id,
                    const std::string& chapter_slug, std::uint64_t gen);
    void remove_manga(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    void add_to_library(const HttpClient& client, const std::string& plugin, const std::string& id,
                        const std::string& name, const std::string& cover, std::uint64_t gen);
    // dgui-migrate-via-search: replace state.migrate_from with this candidate.
    // No generation: the outcome lands in AppState even after the user walks away.
    void migrate_here(AppState& state);
    void toggle_skip(const HttpClient& client, const std::string& plugin, const std::string& id,
                     const std::string& chapter_id, bool next_skipped, std::uint64_t gen);
    void toggle_read(const HttpClient& client, const std::string& plugin, const std::string& id,
                     const std::string& chapter_id, bool next_read, std::uint64_t gen);
    void set_all_read(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_read,
                      std::uint64_t gen);
    // REQ-DGUI-36: re-read the per-chapter counters while the prefetch worker is
    // still filling them. One POST /chapter/state for the whole table.
    void poll_counters(const HttpClient& client, const std::string& plugin, const std::string& id,
                       std::uint64_t gen);

public:
    /** \brief True while the counters poll is still following the prefetch worker.
     *
     *  The event-driven loop sleeps on glfwWaitEvents, so the poll needs its own
     *  wake-up: main.cpp asks for frames while this is true. */
    [[nodiscard]] bool counters_polling() const {
        std::lock_guard lock(mutex_);
        return counters_armed_ || poll_in_flight_;
    }

private:
    void set_pinned(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_pinned,
                    std::uint64_t gen);
    void set_dim(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_dim,
                 std::uint64_t gen);
    // kind: 1 = alt detail candidates, 2 = alt cover candidates.
    void open_enrich(const HttpClient& client, const std::string& plugin, const std::string& id, int kind,
                     std::uint64_t gen);
    void apply_chosen(const HttpClient& client, const std::string& plugin, const std::string& id, ChosenPatch patch,
                      std::string label, std::uint64_t gen);
    void reset_cover(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);

    /**
     * rief Top bar: back navigation, saved/unsaved row actions, status line.
     */
    void render_header_actions(AppState& state, const std::string& plugin, const std::string& manga_id,
                               const std::string& display_title, const DetailMetadata& detail_snap,
                               std::uint64_t active_gen, bool in_library, bool pinned, bool dimmed,
                               bool is_loading, bool is_refreshing, bool is_exporting, bool is_removing,
                               bool is_adding, bool is_migrating, bool is_pin_pending, bool is_dim_pending,
                               const std::string& error, const std::string& status_msg);

    /**
     * rief Cover, metadata chips, synopsis, and primary read/enrich action row.
     */
    void render_metadata_card(AppState& state, const std::string& plugin, const std::string& manga_id,
                              const std::string& display_title, const DetailMetadata& detail_snap,
                              const std::vector<ChapterItem>& chapters_snap, std::uint64_t active_gen,
                              bool is_loading, bool is_bulk_pending, bool is_pin_pending, bool pinned,
                              bool in_library, bool dimmed, int enrich_kind, bool enrich_busy);

    /**
     * rief Alt detail / alt cover picker window.
     */
    void render_enrich_picker(AppState& state, const std::string& plugin, const std::string& manga_id,
                              std::uint64_t active_gen, int enrich_kind, bool enrich_busy,
                              const std::string& enrich_error, const std::vector<EnrichCandidate>& enrich_snap,
                              const std::string& chosen_json_snap);

    /**
     * rief One source's candidate cover grid in the alt cover picker.
     */
    void render_cover_candidates(AppState& state, const std::string& manga_id,
                                 const std::vector<EnrichCandidate>& enrich_snap,
                                 const std::function<void(ChosenPatch, const char*)>& run_patch,
                                 bool enrich_busy);

    /**
     * rief Chapter filter bar; returns true when no chapter is visible.
     */
    bool render_chapter_filter(const std::vector<ChapterItem>& chapters_snap, bool is_loading,
                               const std::string& error, std::vector<const ChapterItem*>& visible);

    /**
     * rief Chapter table: number/title read shortcuts, read/skip toggles, CBZ export.
     */
    void render_chapter_table(AppState& state, const std::string& plugin, const std::string& manga_id,
                              const std::string& display_title, const DetailMetadata& detail_snap,
                              const std::vector<const ChapterItem*>& visible, std::uint64_t active_gen,
                              bool is_bulk_pending, bool is_exporting, const std::string& exporting_chapter);

    mutable std::mutex mutex_;
    std::uint64_t request_gen_ = 0;
    std::string loaded_plugin_;
    std::string loaded_id_;
    bool loading_ = false;
    bool refreshing_ = false;
    bool exporting_ = false;
    std::string exporting_chapter_;
    bool removing_ = false;
    bool adding_ = false;
    bool bulk_flag_pending_ = false;
    bool has_online_update_ = false;
    bool last_online_ = false;
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
    bool mark_library_dirty_ = false;
    bool navigate_to_library_ = false;
    bool in_library_ = false;
    bool pinned_ = false;
    bool dim_pending_ = false;
    bool pin_pending_ = false;
    bool sort_desc_ = true;
    bool hide_read_ = false;
    bool migrating_ = false; // POST /api/migrate in flight (Migrate here)
    // dgui-migrate-clears-pending: the worker never writes AppState, so the
    // outcome waits here until the render thread applies it (REQ-DGUI-32).
    bool has_migration_result_ = false;
    bool migration_ok_ = false;
    // Failure text carried with the outcome so Search can show the cause instead
    // of a banner that only says the migration is pending.
    std::string migration_error_;
    // The pair POSTed to /api/migrate. The outcome only drops a pending source
    // that still matches it, so cancelling and starting another migration while
    // the first POST is in flight cannot clear the new one.
    std::string migrated_from_plugin_;
    std::string migrated_from_id_;
    int enrich_kind_ = 0; // 0 closed, 1 alt detail, 2 alt cover
    bool enrich_busy_ = false;
    bool focus_picker_ = false; // SetNextWindowFocus once, on the open frame
    std::string enrich_error_;
    std::string chosen_json_ = "{}"; // stored overlay, merged into every POST (it is full-overwrite)
    std::vector<EnrichCandidate> enrich_cands_;
    std::string error_;
    std::string status_msg_;
    DetailMetadata detail_;
    std::vector<ChapterItem> chapters_;
    // REQ-DGUI-36: armed by a reader position save, cleared when Detail is left.
    // The prefetch worker keeps writing after the save returns, so one reload
    // cannot observe the files; this polls until the counters stop moving.
    bool counters_armed_ = false;
    bool poll_in_flight_ = false;
    std::chrono::steady_clock::time_point last_move_{}; // last poll that saw the counters advance
    std::chrono::steady_clock::time_point last_poll_{};
    char filter_buf_[256] = {};
    BackgroundWorker worker_;
};

} // namespace dgui
