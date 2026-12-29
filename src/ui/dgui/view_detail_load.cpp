#include "view_detail_internal.hpp"

namespace dgui {

void DetailView::poll_counters(const HttpClient& client, const std::string& plugin, const std::string& id,
                               std::uint64_t gen) {
    std::vector<std::string> ids;
    {
        std::lock_guard lock(mutex_);
        ids.reserve(chapters_.size());
        for (const auto& ch : chapters_) {
            ids.push_back(ch.id);
        }
    }
    if (ids.empty()) {
        return;
    }
    detail::ChapterStateRequest req;
    req.plugin = plugin;
    req.slug = id;
    req.ids = std::move(ids);
    worker_.post([this, client, req = std::move(req), gen]() {
        std::string payload;
        if (glz::write_json(req, payload) != glz::error_code::none) {
            std::lock_guard lock(mutex_);
            poll_in_flight_ = false;
            return;
        }
        const HttpResponse resp = client.post_json("/chapter/state", payload);
        std::lock_guard lock(mutex_);
        poll_in_flight_ = false;
        // A stale poll (title switched) drops its body; a failed poll keeps the
        // counters already on screen (REQ-DGUI-36).
        if (gen != request_gen_ || !resp.ok()) {
            return;
        }
        const int before = total_cached_pages(chapters_);
        detail::apply_chapter_state_payload(resp.body, chapters_);
        // A quiet sample proves nothing -- the worker walks its window one fetch
        // at a time and the reload's own sample lands before it writes. Keep
        // asking until the counters have sat still for the grace window.
        if (total_cached_pages(chapters_) != before) {
            last_move_ = std::chrono::steady_clock::now();
        } else if (counters_settled(last_move_, std::chrono::steady_clock::now())) {
            counters_armed_ = false;
        }
    });
}

void DetailView::load_manga(const HttpClient& client, const SelectedManga& target, std::uint64_t gen) {
    worker_.post([this, client, target, gen]() {
        const std::string encoded_pair = url_encode(target.plugin) + "/" + url_encode(target.id);
        const HttpResponse detail_resp = client.get("/api/detail/" + encoded_pair);
        const HttpResponse chapters_resp = client.get("/api/chapters/" + encoded_pair);
        const HttpResponse pos_resp = client.get("/api/position/" + encoded_pair);
        // library-pin: no dedicated saved-row endpoint exists, so the pin state
        // comes from the same envelope the Web detail page reads.
        const HttpResponse lib_resp = client.get("/api/library");
        bool in_library = false;
        bool pinned = false;
        find_library_row(lib_resp.body, target.plugin, target.id, in_library, pinned);

        DetailMetadata parsed_detail;
        std::vector<ChapterItem> parsed_chapters;
        std::string err;
        bool ch_cached = false;

        if (!detail_resp.ok()) {
            err = detail_resp.status == 0
                      ? "Cannot reach daemon at " + client.base_url()
                      : "HTTP " + std::to_string(detail_resp.status) + " from /api/detail";
        } else if (!detail::parse_detail_payload(detail_resp.body, target.plugin, target.id, target.title, parsed_detail,
                                         err)) {
            // err populated by parse_detail_payload
        } else if (!chapters_resp.ok()) {
            err = chapters_resp.status == 0
                      ? "Cannot reach daemon at " + client.base_url()
                      : "HTTP " + std::to_string(chapters_resp.status) + " from /api/chapters";
        } else if (!detail::parse_chapters_payload(chapters_resp.body, parsed_chapters, ch_cached, err)) {
            // err populated by parse_chapters_payload
        }

        if (err.empty()) {
            parsed_detail.cached = parsed_detail.cached || ch_cached;
            if (!parsed_chapters.empty()) {
                detail::ChapterStateRequest st_req;
                st_req.plugin = target.plugin;
                st_req.slug = target.id;
                st_req.ids.reserve(parsed_chapters.size());
                for (const auto& ch : parsed_chapters) {
                    st_req.ids.push_back(ch.id);
                }
                std::string st_payload;
                if (glz::write_json(st_req, st_payload) == glz::error_code::none) {
                    const HttpResponse st_resp = client.post_json("/chapter/state", st_payload);
                    if (st_resp.ok()) {
                        detail::apply_chapter_state_payload(st_resp.body, parsed_chapters);
                    }
                }
            }
            if (pos_resp.ok()) {
                glz::generic pos_json;
                if (glz::read_json(pos_json, pos_resp.body) == glz::error_code::none && pos_json.is_object()) {
                    const auto& po = pos_json.get_object();
                    const double ch = json_double(po, "ch", 0.0);
                    if (ch > 0.0) {
                        parsed_detail.has_position = true;
                        parsed_detail.pos_ch = ch;
                        parsed_detail.pos_page = std::max(1, json_int(po, "page", 1));
                    }
                }
            }
        }

        const std::string chosen = enrichment_chosen_json(detail_resp.body);
        const bool online = (detail_resp.status > 0) || (chapters_resp.status > 0);
        std::lock_guard lock(mutex_);
        if (gen != request_gen_) {
            return;
        }
        loading_ = false;
        has_online_update_ = true;
        last_online_ = online;
        in_library_ = in_library;
        pinned_ = pinned;
        if (err.empty()) {
            detail_ = std::move(parsed_detail);
            chapters_ = std::move(parsed_chapters);
            chosen_json_ = chosen;
            error_.clear();
        } else {
            error_ = std::move(err);
        }
    });
}

// REQ-DGUI-33: drain background work into AppState on every frame, not only
// while Detail paints. A migrate POST that lands after the user walked away
// (recompute_dup_groups can take seconds) must still drop the pending source,
// otherwise the Search banner and the disabled exchange control never clear.
bool DetailView::sync(AppState& state) {
    std::lock_guard lock(mutex_);
    if (has_online_update_) {
        state.report_request(last_online_);
        has_online_update_ = false;
    }
    if (mark_library_dirty_) {
        state.library_dirty = true;
        mark_library_dirty_ = false;
    }
    bool navigated = false;
    if (has_migration_result_) {
        has_migration_result_ = false;
        // Only the pending source this POST replaced may be dropped: cancelling
        // and starting another migration mid-flight must not clear the new one.
        if (migration_result_matches(state.migrate_from.plugin, state.migrate_from.id, migrated_from_plugin_,
                                    migrated_from_id_)) {
            state.apply_migration_result(migration_ok_, migration_error_);
        }
        if (migration_ok_) {
            // Only yank the user to the grid when they are still looking at the
            // replaced row; a user who already walked to Search keeps their page.
            navigated = state.active_view == View::Detail;
        }
    }
    if (navigate_to_library_) {
        navigate_to_library_ = false; // clear it regardless: a stale flag would yank a later Detail visit
        navigated = state.active_view == View::Detail;
    }
    if (navigated) {
        loaded_plugin_.clear();
        loaded_id_.clear();
        state.active_view = View::Library;
    }
    return navigated;
}

} // namespace dgui
