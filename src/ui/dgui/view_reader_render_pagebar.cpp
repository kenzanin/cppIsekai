#include "view_reader.hpp"

#include "ui_style.hpp"

namespace dgui {

void ReaderView::render_page_bar(ReaderView& self, AppState& state, const std::vector<ViewRange>& views,
                                  const ViewRange& view, int page_count, bool at_end,
                                  const std::string& next_ch_id, double next_ch,
                                  int& page, bool& page_changed, int saved_page, bool done) {
    // ---- page bar ----
    if (self.chrome_) {
        // No title here: chrome row 1 already carries the identity, and repeating it
        // pushed the page grid past the right edge (pages 13+ were clipped).
        ImGui::BeginDisabled(page_count == 0);
        if (ImGui::Button("Prev Page") && view.first > 1) {
            page = view_step(views, page, -1);
            page_changed = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(page_count <= 1);
        if (uses_page_grid(page_count)) {
            // Small chapter: every page is a button; current page is highlighted.
            for (int p = 1; p <= page_count; ++p) {
                if (p > 1) {
                    ImGui::SameLine();
                }
                const bool cur = (p == page);
                if (cur) {
                    ImGui::PushStyleColor(ImGuiCol_Button,
                                          ImVec4(dgui::colors::kAccent.x, dgui::colors::kAccent.y,
                                                 dgui::colors::kAccent.z, 0.22f));
                    ImGui::PushStyleColor(ImGuiCol_Text, dgui::colors::kAccent);
                }
                if (ImGui::Button(std::to_string(p).c_str())) {
                    if (p != page) {
                        page = p;
                        page_changed = true;
                    }
                }
                if (cur) {
                    ImGui::PopStyleColor(2);
                }
            }
        } else {
            // Large chapter: page dropdown listing `p n / m`.
            const std::string preview = "p " + std::to_string(page) + " / " + std::to_string(page_count);
            ImGui::SetNextItemWidth(120.0f);
            if (ImGui::BeginCombo("##page", preview.c_str())) {
                for (int p = 1; p <= page_count; ++p) {
                    const std::string label = "p " + std::to_string(p) + " / " + std::to_string(page_count);
                    if (ImGui::Selectable(label.c_str(), p == page)) {
                        if (p != page) {
                            page = p;
                            page_changed = true;
                        }
                    }
                }
                ImGui::EndCombo();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (is_spread(self.mode_) && view.last > view.first) {
            ImGui::TextColored(dgui::colors::kText, "p %d-%d / %d", view.first, view.last, page_count);
        } else {
            ImGui::TextColored(dgui::colors::kText, "%d / %d", page, page_count);
        }
        ImGui::SameLine();
        if (at_end && !next_ch_id.empty()) {
            // The end of a chapter is the one place the reader should offer the next one outright.
            if (ImGui::Button("Next Chapter")) {
                self.go_to_chapter(state, next_ch, next_ch_id);
            }
        } else if (at_end && page_count > 0) {
            if (ImGui::Button("Finish")) {
                {
                    std::lock_guard lock(self.mutex_);
                    self.done_ = true;
                }
                glfwPostEmptyEvent();
            }
        } else if (ImGui::Button("Next Page") && page < page_count) {
            page = view_step(views, page, 1);
            page_changed = true;
        }
        ImGui::EndDisabled();
        if (saved_page != 0 && saved_page != page) {
            ImGui::SameLine();
            ImGui::TextDisabled("(saved p %d)", saved_page);
        }
        if (at_end && !done) {
            ImGui::SameLine();
            ImGui::TextDisabled("End of chapter%s", next_ch_id.empty() ? " - last chapter" : "");
        }
    }
}

} // namespace dgui
