#include "view_reader.hpp"

#include "ui_style.hpp"

namespace dgui {

void ReaderView::render_canvas_keys(ReaderView& self, AppState& state, ImGuiIO& io, ImDrawList* draw,
                                    ImVec2 origin, ImVec2 avail, bool is_loading,
                                    const std::string& error, int page_count, bool done,
                                    int& page, bool& page_changed, float pan_max,
                                    bool show_exit, const ImVec2& exit_min, const ImVec2& exit_max,
                                    const ReaderTarget& target,
                                    const std::function<void(int)>& turn) {
    if (show_exit) {
        draw->AddRectFilled(exit_min, exit_max, IM_COL32(24, 24, 30, 205), 8.0f);
        draw->AddRect(exit_min, exit_max, IM_COL32(52, 211, 153, 200), 8.0f, 0, 1.5f);
        const ImVec2 text_sz = ImGui::CalcTextSize("Back to Detail");
        draw->AddText(ImVec2((exit_min.x + exit_max.x - text_sz.x) * 0.5f,
                             (exit_min.y + exit_max.y - text_sz.y) * 0.5f),
                      IM_COL32(245, 245, 245, 255), "Back to Detail");
        ImGui::SetCursorScreenPos(exit_min);
        ImGui::InvisibleButton("##back_to_detail", ImVec2(exit_max.x - exit_min.x, exit_max.y - exit_min.y));
        if (ImGui::IsItemClicked()) {
            self.back_to_detail(self, state, target);
        }
    }

    // Keyboard page turn mirrors the canvas tap zones (arrows and PageUp/PageDown step screens).
    if (!is_loading && error.empty() && page_count > 0 && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        const bool right = ImGui::IsKeyPressed(ImGuiKey_RightArrow, true);
        const bool left = ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true);
        const bool page_down = ImGui::IsKeyPressed(ImGuiKey_PageDown);
        const bool page_up = ImGui::IsKeyPressed(ImGuiKey_PageUp);
        const bool home = ImGui::IsKeyPressed(ImGuiKey_Home);
        const bool end = ImGui::IsKeyPressed(ImGuiKey_End);
        const bool space = ImGui::IsKeyPressed(ImGuiKey_Space);
        const int delta = page_delta(right, left, page_down, page_up, home, end, space, ImGui::GetIO().KeyShift, page,
                                     page_count, self.mode_, self.direction_);
        if (delta != 0) {
            if (home || end) {
                page = std::clamp(page + delta, 1, page_count);
                page_changed = true;
            } else {
                turn(delta);
            }
        }
        // ArrowDown/ArrowUp are pan-first, like the web reader (REQ-DGUI-48): 80% of the pane,
        // and only an arrow that cannot move any further turns the page. Webtoon scrolls the strip.
        const bool down = ImGui::IsKeyPressed(ImGuiKey_DownArrow, true);
        const bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow, true);
        if (down != up) {
            const float step = (down ? 1.0f : -1.0f) * avail.y * 0.8f;
            if (self.mode_ == ReadMode::Webtoon) {
                self.pan_target_.y -= step; // pan.y is the strip offset: moving down lowers it
            } else {
                const ArrowStep moved = arrow_step(self.pan_target_.y, pan_max, step, false);
                self.pan_target_.y = moved.pan_y;
                if (moved.turn) {
                    turn(down ? 1 : -1);
                }
            }
        }
        // + / - zoom, 0 reset (same 1.15 step as the toolbar buttons).
        if (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)) {
            self.zoom_target_ = std::min(10.0f, self.zoom_target_ * 1.15f);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)) {
            self.zoom_target_ = std::max(0.1f, self.zoom_target_ / 1.15f);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_0) || ImGui::IsKeyPressed(ImGuiKey_Keypad0)) {
            self.zoom_target_ = 1.0f;
            self.pan_ = ImVec2(0.0f, 0.0f);
            self.pan_target_ = ImVec2(0.0f, 0.0f);
        }
    }
    // Escape leaves the reader (same as the Back button).
    if (!ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        self.back_to_detail(self, state, target);
    }
    ImGui::EndChild();

}

} // namespace dgui
