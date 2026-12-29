#include "view_reader.hpp"

#include "ui_style.hpp"

#include <cstdio>

namespace dgui {

void ReaderView::back_to_detail(ReaderView& self, AppState& state, const ReaderTarget& target) {
    {
        std::lock_guard lock(self.mutex_);
        self.done_ = false;
    }
    if (state.selected_manga.plugin != target.plugin || state.selected_manga.id != target.id) {
        state.open_detail(target.plugin, target.id, target.title);
    } else {
        state.active_view = View::Detail;
    }
}

void ReaderView::render_chrome(ReaderView& self, AppState& state, const ReaderTarget& target,
                               const std::string& title, const std::string& chapter_label,
                               const std::vector<ChapterOption>& chapters, const std::string& ch_id,
                               const std::string& prev_ch_id, const std::string& next_ch_id, double prev_ch,
                               double next_ch, const ViewRange& view, int page, int page_count,
                               int& pair_anchor, int& pending_page) {
    // ---- chrome row 1: identity (what am I reading) + the single exit ----
    if (self.chrome_) {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.1f);
        ImGui::TextColored(dgui::colors::kText, "%s", title.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("·  Ch. %s", chapter_label.c_str());

        const float exit_w = button_run_width({"< Detail"});
        right_align(exit_w);
        if (ImGui::Button("< Detail")) {
            back_to_detail(self, state, target);
        }

        // ---- chrome row 2: view settings (left) | progress (center) | chapter nav (right) ----
        // Web-parity mode tokens, in the Web reader order.
        const char* modes[] = {"webtoon", "paged", "spread-h", "spread-v"};
        int mode_index = static_cast<int>(self.mode_);
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::Combo("##mode", &mode_index, modes, 4)) {
            self.mode_ = static_cast<ReadMode>(mode_index);
            // Entering a spread anchors the pairing at the open page (Web pairFrom).
            pair_anchor = page;
            pending_page = page;
            {
                std::lock_guard lock(self.mutex_);
                self.webtoon_jump_ = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("-")) {
            self.zoom_target_ = std::max(0.1f, self.zoom_target_ / 1.15f);
        }
        ImGui::SameLine();
        const char* presets[] = {"Fit W", "Fit H", "1:1", "Custom %"};
        int preset = self.fit_ == FitMode::Width ? 0 : (self.fit_ == FitMode::Height ? 1 : 2);
        // Without an explicit width ImGui sizes a combo at 65% of the window and pushes
        // everything after it (chapter dropdown, Detail button) off the right edge.
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::Combo("##preset", &preset, presets, 4)) {
            self.fit_ = preset == 0 ? FitMode::Width : (preset == 1 ? FitMode::Height : FitMode::Original);
            pending_page = page;
            self.zoom_target_ = preset == 2 ? 1.0f : self.zoom_target_;
            self.pan_ = ImVec2(0.0f, 0.0f);
            self.pan_target_ = ImVec2(0.0f, 0.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("+")) {
            self.zoom_target_ = std::min(10.0f, self.zoom_target_ * 1.15f);
        }
        ImGui::SameLine();
        const char* dirs[] = {"ltr", "rtl"};
        int dir_index = self.direction_ == Direction::Rtl ? 1 : 0;
        ImGui::SetNextItemWidth(70.0f);
        if (ImGui::Combo("##direction", &dir_index, dirs, 2)) {
            self.direction_ = dir_index == 1 ? Direction::Rtl : Direction::Ltr;
            pending_page = page;
        }

        // Progress is centered so the eye lands there first when turning pages. A spread shows the
        // pair it covers, like the Web reader's "p 4-5 / 30".
        char prog_buf[64];
        if (is_spread(self.mode_) && view.last > view.first) {
            std::snprintf(prog_buf, sizeof(prog_buf), "p %d-%d / %d", view.first, view.last, page_count);
        } else {
            std::snprintf(prog_buf, sizeof(prog_buf), "%d / %d", page, page_count);
        }
        const float prog_w = ImGui::CalcTextSize(prog_buf).x;
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                             std::max(24.0f, (ImGui::GetContentRegionAvail().x - prog_w) * 0.5f - 200.0f));
        ImGui::TextColored(dgui::colors::kText, "%s", prog_buf);

        // Chapter nav on the right: dropdown to jump, Prev/Next to step.
        // +one ItemSpacing: the combo is a fixed 220px frame and its trailing spacing
        // is not in button_run_width, which clipped "Next Ch" at the right edge.
        const float nav_w =
            button_run_width({"Prev Ch", "Next Ch"}) + 220.0f + ImGui::GetStyle().ItemSpacing.x;
        right_align(nav_w);
        if (!chapters.empty()) {
            const std::string cur = !ch_id.empty() ? ch_id : target.chapter_id;
            std::string current_label = "Ch. " + chapter_label;
            for (const ChapterOption& c : chapters) {
                if (c.id == cur) {
                    current_label = c.title.empty() ? ("Ch. " + chapter_text(c.number)) : c.title;
                    break;
                }
            }
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::BeginCombo("##chapter", current_label.c_str())) {
                for (const ChapterOption& c : chapters) {
                    const std::string label =
                        (c.title.empty() ? ("Ch. " + chapter_text(c.number)) : c.title) +
                        "##" + c.id;
                    const bool selected = (c.id == cur);
                    if (ImGui::Selectable(label.c_str(), selected)) {
                        self.go_to_chapter(state, c.number, c.id);
                    }
                    if (selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(prev_ch_id.empty());
        if (ImGui::Button("Prev Ch")) {
            self.go_to_chapter(state, prev_ch, prev_ch_id);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(next_ch_id.empty());
        if (ImGui::Button("Next Ch")) {
            self.go_to_chapter(state, next_ch, next_ch_id);
        }
        ImGui::EndDisabled();

        ImGui::Separator();
    }
}

} // namespace dgui
