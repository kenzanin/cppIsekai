#include "view_reader.hpp"

#include "ui_style.hpp"

namespace dgui {

void ReaderView::draw_centered_text(ImDrawList* draw, ImVec2 origin, ImVec2 avail, const char* text) {
    const ImVec2 size = ImGui::CalcTextSize(text);
    draw->AddText(ImVec2(origin.x + (avail.x - size.x) * 0.5f, origin.y + (avail.y - size.y) * 0.5f),
                  IM_COL32(150, 150, 165, 255), text);
}

void ReaderView::render_canvas(ReaderView& self, AppState& state, [[maybe_unused]] const ReaderTarget& target,
                               bool is_loading, const std::string& error, int page_count, bool done,
                               const std::vector<std::string>& pages, const std::vector<ViewRange>& views,
                               const ViewRange& view, int strip_first, int strip_last,
                               const std::string& next_ch_id, double next_ch,
                               const std::string& prev_ch_id, double prev_ch,
                               int& page, bool& page_changed, bool& strip_scrolled,
                               float& pan_max, float& wheel_dy, [[maybe_unused]] int pair_anchor,
                               [[maybe_unused]] int pending_page, [[maybe_unused]] int saved_page) {
    // ---- canvas ----
    // Reserve the page bar's row so the bar is not pushed off the bottom edge.
    const float bar_h = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;

    ImGui::BeginChild("ReaderCanvas", ImVec2(0.0f, self.chrome_ ? -bar_h : 0.0f), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    // REQ-DGUI-34: the chrome exit sits at the window bottom and a full-page image pushes it out
    // of view, so once the reader steps past the last page of the last chapter the canvas carries
    // its own exit on top of the finished-title overlay.
    const bool show_exit = shows_chapter_exit(done);
    ImVec2 exit_min(0.0f, 0.0f);
    ImVec2 exit_max(0.0f, 0.0f);
    if (show_exit) {
        const ImVec2 text_sz = ImGui::CalcTextSize("Back to Detail");
        const ImVec2 size(text_sz.x + 28.0f, text_sz.y + 16.0f);
        // Bottom-right: the chrome-hidden page indicator owns the bottom centre, and a pill
        // there would be drawn under it.
        exit_min = ImVec2(origin.x + avail.x - size.x - 12.0f, origin.y + avail.y - size.y - 12.0f);
        exit_max = ImVec2(exit_min.x + size.x, exit_min.y + size.y);
    }

    // Vertical pan bound of the current screen, read by the arrow keys (REQ-DGUI-48).
    // Wheel delta held back for the paged branch, where the bound is known.
    // Page turn shared by the keyboard, the tap zones and the page bar: step inside the chapter and
    // wrap into the neighbouring one at the edges. A spread steps a whole screen (two pages), and the
    // step past the last page of the last chapter ends the title instead of doing nothing.
    auto turn = [&](int step) {
        if (step == 0) {
            return;
        }
        const int target = view_step(views, page, step > 0 ? 1 : -1);
        if (target != page) {
            page = target;
            page_changed = true;
        } else if (step > 0) {
            if (!next_ch_id.empty()) {
                self.go_to_chapter(state, next_ch, next_ch_id);
            } else if (at_title_end(page_count, view.last, false)) {
                {
                    std::lock_guard lock(self.mutex_);
                    self.done_ = true;
                }
                glfwPostEmptyEvent();
            }
        } else if (!prev_ch_id.empty()) {
            self.go_to_chapter(state, prev_ch, prev_ch_id);
        }
    };

    // Click without drag = the web reader's tap zones (a drag is a pan, not a page turn).
    // This runs whether or not the visible image decoded: a failed page used to leave the
    // canvas with no mouse handler at all, so the reader could only be driven by keyboard.
    // A click on the exit pill must not also turn the page or toggle the chrome.
    ImGuiIO& io = ImGui::GetIO();
    if (canvas_tap_enabled(is_loading, error, page_count) && ImGui::IsWindowHovered() &&
        ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
        !(show_exit && ImGui::IsMouseHoveringRect(exit_min, exit_max)) &&
        is_tap(io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left], io.MouseDragThreshold)) {
        const int zone = page_third(io.MousePos.x - origin.x, avail.x);
        if (zone == 0) {
            self.chrome_ = !self.chrome_;
            glfwPostEmptyEvent(); // the toolbar was already drawn this frame
        } else {
            turn(self.direction_ == Direction::Rtl ? -zone : zone); // rtl mirrors tap zones
        }
    }

    std::vector<Texture> strip;
    std::vector<Texture> visible;
    bool all_ready = true;
    float k = ease_step(io.DeltaTime);
    const bool hovered = ImGui::IsWindowHovered();
    render_canvas_pages(self, state, io, draw, origin, avail, is_loading, error, page_count, done,
                        pages, view, strip_first, strip_last, page, page_changed, strip_scrolled,
                        pan_max, wheel_dy, strip, visible, all_ready, k, hovered,
                        show_exit, exit_min, exit_max, target, turn);
}

} // namespace dgui
