#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::render(AppState& state) {
    if (sync(state)) {
        return; // navigated to Library: nothing of Detail paints this frame
    }
    bool trigger_load = false;
    std::uint64_t active_gen = 0;
    SelectedManga target;
    bool is_loading = false;
    bool is_refreshing = false;
    bool is_exporting = false;
    std::string exporting_chapter;
    bool is_removing = false;
    bool is_adding = false;
    bool is_migrating = false;
    bool is_bulk_pending = false;
    bool poll_now = false;
    bool in_library = false;
    bool pinned = false;
    bool is_pin_pending = false;
    bool dimmed = false;
    bool is_dim_pending = false;
    std::string error;
    std::string status_msg;
    DetailMetadata detail_snap;
    std::vector<ChapterItem> chapters_snap;
    int enrich_kind = 0;
    bool enrich_busy = false;
    std::string enrich_error;
    std::vector<EnrichCandidate> enrich_snap;
    std::string chosen_json_snap;

    {
        std::lock_guard lock(mutex_);
        const bool selection_changed =
            state.selected_manga.plugin != loaded_plugin_ || state.selected_manga.id != loaded_id_;
        // REQ-DGUI-37: the daemon came back while this title's load had failed;
        // reload it instead of leaving the header and chapter table empty.
        const bool resync = state.take_resync(resync_seen_);
        if (selection_changed || (resync && !state.selected_manga.id.empty() && !loading_)) {
            loaded_plugin_ = state.selected_manga.plugin;
            loaded_id_ = state.selected_manga.id;
            ++request_gen_;
            error_.clear();
            status_msg_.clear();
            detail_ = DetailMetadata{};
            detail_.name = state.selected_manga.title.empty() ? state.selected_manga.id : state.selected_manga.title;
            chapters_.clear();
            filter_buf_[0] = '\0';
            refreshing_ = false;
            exporting_ = false;
            removing_ = false;
            bulk_flag_pending_ = false;
            enrich_kind_ = 0;
            enrich_busy_ = false;
            focus_picker_ = false;
            enrich_error_.clear();
            enrich_cands_.clear();
            chosen_json_ = "{}";
            counters_armed_ = false; // the old title's prefetch is not this table's
            poll_in_flight_ = false;
            last_move_ = {};
            loading_ = true;
            trigger_load = !state.selected_manga.id.empty();
            target = state.selected_manga;
        }
        const bool has_selection = !state.selected_manga.id.empty();
        if (detail_needs_reload(selection_changed, state.position_dirty, has_selection)) {
            // The reader moved the position and the per-chapter read/cache counters
            // with it. Nothing else consumes this flag, so without the reload the
            // header keeps the position it loaded *before* reading: "Continue Read"
            // would then reopen -- and re-save -- the chapter the user already left.
            state.position_dirty = false;
            if (!selection_changed) {
                // REQ-DGUI-36: the prefetch worker is still writing the window's
                // spill into chapter N+1 when this reload lands, so one read cannot
                // see those files. Arm the counters poll to follow them.
                counters_armed_ = true;
                last_move_ = std::chrono::steady_clock::now(); // grace runs from the save, not from a stale sample
                last_poll_ = std::chrono::steady_clock::now();
                ++request_gen_; // a same-title reload must invalidate the load already in flight
            }
            loading_ = true;
            trigger_load = true;
            target = state.selected_manga;
        } else if (!has_selection) {
            loading_ = false; // selection cleared: nothing is in flight
        }
        // Detail is the only caller, so leaving the view simply stops the poll;
        // the arm survives and resumes when the user comes back.
        if (counters_poll_due(counters_armed_, poll_in_flight_, loading_, !chapters_.empty(),
                              std::chrono::steady_clock::now() - last_poll_)) {
            poll_in_flight_ = true;
            last_poll_ = std::chrono::steady_clock::now();
            poll_now = true;
        }

        active_gen = request_gen_;
        is_loading = loading_;
        is_refreshing = refreshing_;
        is_exporting = exporting_;
        exporting_chapter = exporting_chapter_;
        is_removing = removing_;
        is_adding = adding_;
        is_migrating = migrating_;
        is_bulk_pending = bulk_flag_pending_;
        in_library = in_library_;
        pinned = pinned_;
        is_pin_pending = pin_pending_;
        dimmed = (detail_.status_flags & 64) != 0; // kDim: persisted dim+blur cover toggle
        is_dim_pending = dim_pending_;
        error = error_;
        status_msg = status_msg_;
        detail_snap = detail_;
        chapters_snap = chapters_;
        enrich_kind = enrich_kind_;
        enrich_busy = enrich_busy_;
        enrich_error = enrich_error_;
        enrich_snap = enrich_cands_;
        chosen_json_snap = chosen_json_;
    }

    if (trigger_load) {
        load_manga(state.client, target, active_gen);
    }
    if (poll_now) {
        poll_counters(state.client, state.selected_manga.plugin, state.selected_manga.id, active_gen);
    }

    if (state.selected_manga.plugin.empty() || state.selected_manga.id.empty()) {
        if (ImGui::Button(detail_back_label(state.detail_origin))) {
            state.active_view = state.detail_origin;
        }
        ImGui::Separator();
        ImGui::TextDisabled("No manga selected.");
        return;
    }

    const std::string& plugin = state.selected_manga.plugin;
    const std::string& manga_id = state.selected_manga.id;
    const std::string display_title =
        !detail_snap.name.empty() ? detail_snap.name
                                  : (!state.selected_manga.title.empty() ? state.selected_manga.title : manga_id);

    render_header_actions(state, plugin, manga_id, display_title, detail_snap, active_gen, in_library, pinned,
                          dimmed, is_loading, is_refreshing, is_exporting, is_removing, is_adding, is_migrating,
                          is_pin_pending, is_dim_pending, error, status_msg);
    render_metadata_card(state, plugin, manga_id, display_title, detail_snap, chapters_snap, active_gen, is_loading,
                         is_bulk_pending, is_pin_pending, pinned, in_library, dimmed, enrich_kind, enrich_busy);

    // The action row above runs after the cover was drawn, and the modal is drawn
    // after the snapshot: re-read the live state so a click shows up in this frame.
    {
        std::lock_guard lock(mutex_);
        enrich_kind = enrich_kind_;
        enrich_busy = enrich_busy_;
        enrich_error = enrich_error_;
        enrich_snap = enrich_cands_;
    }

    render_enrich_picker(state, plugin, manga_id, active_gen, enrich_kind, enrich_busy, enrich_error, enrich_snap,
                         chosen_json_snap);

    ImGui::Separator();

    std::vector<const ChapterItem*> visible;
    if (render_chapter_filter(chapters_snap, is_loading, error, visible)) {
        return;
    }
    render_chapter_table(state, plugin, manga_id, display_title, detail_snap, visible, active_gen, is_bulk_pending,
                         is_exporting, exporting_chapter);
}

} // namespace dgui
