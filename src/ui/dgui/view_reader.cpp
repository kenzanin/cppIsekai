#include "view_reader.hpp"

#include "ui_style.hpp"

#include <cmath>
#include <cstdio>
#include <utility>

namespace dgui {

// glaze reflection needs external linkage (same reason as view_detail's request structs).
namespace reader_ui {

struct PositionRequest {
    std::string plugin;
    std::string manga;
    std::string chapter;
    int page = 1;
    double chapter_number = 0.0;
    std::string direction = "ltr";
    std::string mode = "paged";
    std::string zoom = "fit-w";
};

} // namespace reader_ui

void ReaderView::render(AppState& state) {
    const ReaderTarget target = state.reader_target;
    if (target.plugin.empty() || target.id.empty()) {
        if (ImGui::Button("< Back to Library")) {
            state.active_view = View::Library;
        }
        ImGui::Separator();
        ImGui::TextDisabled("No chapter selected.");
        return;
    }

    const std::string key = target.plugin + '|' + target.id + '|' + chapter_path_number(target.chapter_num) + '|' +
                            target.chapter_id;
    std::uint64_t gen = 0;
    bool trigger = false;
    bool is_loading = false;
    std::string error;
    std::vector<std::string> pages;
    std::string ch_id;
    std::string prev_ch_id;
    std::string next_ch_id;
    double prev_ch = 0.0;
    double next_ch = 0.0;
    std::vector<ChapterOption> chapters;
    int page = 1;
    int pair_anchor = 1;
    bool done = false;
    int saved_page = 0;
    int pending_page = 0;
    {
        std::lock_guard lock(mutex_);
        if (mark_library_dirty_) {
            mark_library_dirty_ = false;
            state.library_dirty = true;
            state.position_dirty = true;
        }
        const bool resync = state.take_resync(resync_seen_);
        if (key != loaded_key_) {
            loaded_key_ = key;
            ++gen_;
            loading_ = true;
            error_.clear();
            pages_.clear();
            failed_shown_.clear();
            ch_id_.clear();
            prev_ch_id_.clear();
            next_ch_id_.clear();
            prev_ch_ = 0.0;
            next_ch_ = 0.0;
            page_ = 1;
            pair_anchor_ = 1;
            webtoon_first_ = 0;
            webtoon_jump_ = true;
            done_ = false;
            saved_page_ = 0;
            pending_page_ = 0;
            zoom_ = 1.0f;
            zoom_target_ = 1.0f;
            pan_ = ImVec2(0.0f, 0.0f);
            pan_target_ = ImVec2(0.0f, 0.0f);
            trigger = true;
        } else if (resync && !loading_ && (!error_.empty() || pages_.empty())) {
            // REQ-DGUI-37: this chapter's load failed while the daemon was down and
            // the key never changes, so without this the canvas keeps the error text
            // forever. Only a canvas with nothing usable on it reloads -- a working
            // page must not blank itself for a probe.
            ++gen_;
            loading_ = true;
            error_.clear();
            failed_shown_.clear();
            trigger = true;
        }
        if (has_online_update_) {
            state.report_request(last_online_);
            has_online_update_ = false;
        }
        gen = gen_;
        is_loading = loading_;
        error = error_;
        pages = pages_;
        ch_id = ch_id_;
        prev_ch_id = prev_ch_id_;
        next_ch_id = next_ch_id_;
        prev_ch = prev_ch_;
        next_ch = next_ch_;
        chapters = chapters_;
        page = page_;
        pair_anchor = pair_anchor_;
        done = done_;
        saved_page = saved_page_;
        pending_page = pending_page_;
    }

    ensure_chapters(state, target);

    if (trigger) {
        const bool resume = resume_next_;
        resume_next_ = true;
        load(state, target, resume, gen);
    }

    const int page_count = static_cast<int>(pages.size());
    const std::string title = target.title.empty() ? target.id : target.title;
    const std::string chapter_label = chapter_text(target.chapter_num);

    // One exit for every place the reader offers it (chrome row, Escape, canvas pill): coming
    // from the library grid skips Detail, so select this manga before switching. Clearing done_
    // here keeps a finished title from re-showing its overlay when the chapter is reopened.
;

    // Screens of the chapter: one page per view, or pairs anchored where spread was entered.
    const std::vector<ViewRange> views = view_ranges(page_count, mode_, pair_anchor);
    const ViewRange view = views.empty() ? ViewRange{1, 1} : views[static_cast<std::size_t>(view_of(views, page))];
    const bool at_end = chapter_end(page_count, view.last);

    // Webtoon window: the visible row plus its neighbours, so the strip can be scrolled by one page
    // at a time without the whole chapter ever being in flight.
    int strip_first = 1;
    int strip_last = 0;
    if (mode_ == ReadMode::Webtoon && page_count > 0) {
        if (webtoon_jump_) {
            // A page jump (arrow, tap zone, chapter open) puts the target row at the canvas top.
            webtoon_jump_ = false;
            webtoon_first_ = 0;
            pan_ = ImVec2(0.0f, 0.0f);
            pan_target_ = ImVec2(0.0f, 0.0f);
            strip_first = page;
        } else {
            strip_first = std::max(1, page - 1);
        }
        strip_last = std::min(page_count, strip_first + 4);
    }

    render_chrome(*this, state, target, title, chapter_label, chapters, ch_id, prev_ch_id, next_ch_id,
                  prev_ch, next_ch, view, page, page_count, pair_anchor, pending_page);
    bool page_changed = false;
    bool strip_scrolled = false;
    float pan_max = 0.0f;
    float wheel_dy = 0.0f;
    render_canvas(*this, state, target, is_loading, error, page_count, done, pages, views, view,
                  strip_first, strip_last, next_ch_id, next_ch, prev_ch_id, prev_ch,
                  page, page_changed, strip_scrolled, pan_max, wheel_dy, pair_anchor, pending_page,
                  saved_page);

    render_page_bar(*this, state, views, view, page_count, at_end, next_ch_id, next_ch, page,
                    page_changed, saved_page, done);
    // End-of-title notice: the Web reader's "Done" overlay, with a way back to the detail page.
    if (done) {
        ImGui::Separator();
        ImGui::TextColored(dgui::colors::kAccent, "Done - you finished the last chapter.");
        ImGui::SameLine();
        if (ImGui::Button("Back to Detail")) {
            back_to_detail(*this, state, target);
        }
    }

    // REQ-DGUI-08: while chrome is hidden, a non-interactive page indicator pill shows position.
    if (!chrome_ && page_count > 0) {
        const std::string pill = "p " + std::to_string(page) + " / " + std::to_string(page_count);
        const ImVec2 sz = ImGui::CalcTextSize(pill.c_str());
        const ImVec2 pad(8.0f, 4.0f);
        const ImVec2 win_pos = ImGui::GetWindowPos();
        const ImVec2 win_sz = ImGui::GetWindowSize();
        const ImVec2 p_min(win_pos.x + win_sz.x * 0.5f - (sz.x + pad.x * 2.0f) * 0.5f,
                           win_pos.y + win_sz.y - sz.y - pad.y * 2.0f - 8.0f);
        const ImVec2 p_max(p_min.x + sz.x + pad.x * 2.0f, p_min.y + sz.y + pad.y * 2.0f);
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->AddRectFilled(p_min, p_max, IM_COL32(0, 0, 0, 160), 8.0f);
        fg->AddText(ImVec2(p_min.x + pad.x, p_min.y + pad.y), IM_COL32(245, 245, 245, 255), pill.c_str());
    }

    if (page_changed) {
        {
            std::lock_guard lock(mutex_);
            // A webtoon scroll changes the position but not the pan: keep the strip where it is.
            // Any other page change is a jump, which puts the target row at the canvas top.
            if (mode_ == ReadMode::Webtoon && !strip_scrolled) {
                webtoon_jump_ = true;
            }
            page_ = page;
            pending_page_ = page;
            // A new page opens at its top edge, like the web reader's fresh <img>. Webtoon is one
            // continuous strip, so there the pan is already the scroll position and must survive.
            if (mode_ != ReadMode::Webtoon) {
                pan_ = ImVec2(0.0f, 0.0f);
                pan_target_ = ImVec2(0.0f, 0.0f);
            }
        }
        glfwPostEmptyEvent(); // the canvas already drew the previous page this frame
    }
    // Save as soon as nothing is in flight: no timer, so a fully cached chapter (no
    // image events to wake the loop) still persists the position. A burst of page
    // turns collapses into the last one because `pending_page_` is overwritten and
    // the in-flight save holds `saving_`.
    if (pending_page != 0 && !is_loading && error.empty() && !ch_id.empty() && pending_page != saved_page) {
        std::lock_guard lock(mutex_);
        if (!saving_) {
            const int save_page = pending_page;
            pending_page_ = 0;
            saving_ = true;
            save_position(state.client, target, ch_id, save_page, gen);
        }
    }
}

bool ReaderView::animating() const {
    return std::fabs(pan_.x - pan_target_.x) > 0.4f || std::fabs(pan_.y - pan_target_.y) > 0.4f ||
           std::fabs(zoom_ - zoom_target_) > 0.001f;
}

} // namespace dgui
