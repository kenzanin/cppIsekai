#include "view_reader.hpp"

#include "ui_style.hpp"

namespace dgui {

void ReaderView::render_canvas_pages(ReaderView& self, AppState& state, ImGuiIO& io, ImDrawList* draw,
                                     ImVec2 origin, ImVec2 avail, bool is_loading,
                                     const std::string& error, int page_count, bool done,
                                     const std::vector<std::string>& pages, const ViewRange& view,
                                     int strip_first, int strip_last, int& page, bool& page_changed,
                                     bool& strip_scrolled, float& pan_max, float& wheel_dy,
                                     [[maybe_unused]] const std::vector<Texture>& strip,
                                     [[maybe_unused]] const std::vector<Texture>& visible,
                                     [[maybe_unused]] bool all_ready, [[maybe_unused]] float k,
                                     [[maybe_unused]] bool hovered,
                                     bool show_exit, const ImVec2& exit_min, const ImVec2& exit_max,
                                     const ReaderTarget& target,
                                     const std::function<void(int)>& turn) {
    if (done) {
        self.draw_centered_text(draw, origin, avail, "Done - this was the last page of the last chapter.");
    } else if (is_loading) {
        self.draw_centered_text(draw, origin, avail, "Loading chapter...");
    } else if (!error.empty()) {
        self.draw_centered_text(draw, origin, avail, error.c_str());
    } else if (page_count == 0) {
        self.draw_centered_text(draw, origin, avail, "No pages.");
    } else {
        // Every page of the visible screen, fetched through TextureCache (which de-duplicates
        // in-flight work); the reader also warms the neighbouring screens.
        const int warm_first = std::max(1, view.first - 2);
        const int warm_last = std::min(page_count, view.last + 3);
        std::vector<Texture> visible;
        bool all_ready = true;
        for (int p = warm_first; p <= warm_last; ++p) {
            const Texture candidate = state.textures.get(pages[static_cast<std::size_t>(p - 1)]);
            if (p >= view.first && p <= view.last) {
                visible.push_back(candidate);
                all_ready = all_ready && candidate.valid();
            }
        }
        // The webtoon window is its own range: rows above and below the visible one are drawn so
        // the strip scrolls continuously instead of snapping a page at a time.
        std::vector<Texture> strip;
        if (self.mode_ == ReadMode::Webtoon) {
            strip.reserve(static_cast<std::size_t>(strip_last - strip_first + 1));
            for (int p = strip_first; p <= strip_last; ++p) {
                const Texture candidate = state.textures.get(pages[static_cast<std::size_t>(p - 1)]);
                strip.push_back(candidate);
                if (p == page) {
                    all_ready = candidate.valid();
                }
            }
        }
        if (!all_ready) {
            const std::string& first = pages[static_cast<std::size_t>(view.first - 1)];
            const bool failed = state.textures.is_failed(first);
            // A failed page cannot draw, so announce the failure once per page by opening the chrome:
            // the page bar and chapter nav are then reachable without the user having to guess that
            // a centre tap still works. The latch marks the announcement, not the reveal, so a later
            // centre tap can hide the chrome again and stay hidden.
            if (failed && self.failed_shown_ != first) {
                self.failed_shown_ = first;
                if (!self.chrome_) {
                    self.chrome_ = true;
                    glfwPostEmptyEvent();
                }
            }
            self.draw_centered_text(draw, origin, avail, failed ? "Page image failed to load" : "Loading page...");
            ImGui::Dummy(avail);
        } else {
            const bool hovered = ImGui::IsWindowHovered();
            const float k = ease_step(io.DeltaTime);

            // Wheel scrolls a webtoon strip; in the other modes it pans an overflowing page and
            // ctrl+wheel zooms. Dragging always pans directly (an eased drag would trail the cursor).
            if (hovered && io.MouseWheel != 0.0f) {
                if (io.KeyCtrl) {
                    const float base = fit_scale(self.fit_, visible.front().width ? static_cast<float>(visible.front().width) : 0.0f,
                                                 static_cast<float>(visible.front().height), avail.x, avail.y);
                    const float old_target = self.zoom_target_;
                    self.zoom_target_ = std::clamp(self.zoom_target_ * std::pow(1.15f, io.MouseWheel), 0.1f, 10.0f);
                    self.pan_target_ = zoom_anchored_pan(
                        self.pan_target_,
                        ImVec2(io.MousePos.x - (origin.x + avail.x * 0.5f), io.MousePos.y - origin.y),
                        base * old_target, base * self.zoom_target_);
                } else if (self.mode_ == ReadMode::Webtoon) {
                    self.pan_target_.y += io.MouseWheel * 60.0f;
                } else {
                    wheel_dy = io.MouseWheel * 60.0f;
                }
            }
            if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const ImVec2 delta = io.MouseDelta;
                self.pan_.x += delta.x;
                self.pan_.y += delta.y;
                self.pan_target_.x += delta.x;
                self.pan_target_.y += delta.y;
            }
            self.zoom_ = smooth_to(self.zoom_, self.zoom_target_, k, 0.001f);
            self.pan_ = ImVec2(smooth_to(self.pan_.x, self.pan_target_.x, k, 0.4f), smooth_to(self.pan_.y, self.pan_target_.y, k, 0.4f));

            if (self.mode_ == ReadMode::Webtoon) {
                // A strip is taller than the canvas by design, so pan.y is a document offset clamped
                // against the strip, not the canvas: wheel/drag scroll it and the topmost row that is
                // still visible becomes the reading position (what the Web reader saves).
                std::vector<ImVec2> natural;
                for (const Texture& t : strip) {
                    natural.emplace_back(static_cast<float>(t.width), static_cast<float>(t.height));
                }
                const float strip_w = self.fit_ == FitMode::Width ? avail.x : std::max(avail.x, natural.empty() ? avail.x : natural.front().x * self.zoom_);
                const std::vector<float> rows = strip_rows(natural, strip_w * self.zoom_);
                const float total_h = strip_height(rows, 2.0f);
                // The window slides with the reading position: correct the pan by exactly the rows
                // that entered or left it, so the strip scrolls continuously instead of jumping a
                // whole row whenever the first page of the window changes.
                self.pan_.y = webtoon_slide_pan(self.pan_.y, self.webtoon_rows_, self.webtoon_first_, rows, strip_first, 2.0f);
                self.pan_target_.y = webtoon_slide_pan(self.pan_target_.y, self.webtoon_rows_, self.webtoon_first_, rows, strip_first, 2.0f);
                self.webtoon_rows_ = rows;
                self.webtoon_first_ = strip_first;
                self.pan_.y = clamp_strip_pan(self.pan_.y, total_h, avail.y);
                // The target carries the scroll intent: overwriting it with the eased value would
                // throw away the rest of every wheel notch and make the strip creep in tiny steps.
                self.pan_target_.y = clamp_strip_pan(self.pan_target_.y, total_h, avail.y);
                float y = origin.y + self.pan_.y;
                const float x = origin.x + (avail.x - strip_w * self.zoom_) * 0.5f;
                for (std::size_t i = 0; i < strip.size(); ++i) {
                    draw->AddImage(static_cast<ImTextureID>(strip[i].id), ImVec2(x, y),
                                   ImVec2(x + strip_w * self.zoom_, y + rows[i]));
                    y += rows[i] + 2.0f;
                }
                const int top = webtoon_top_page(rows, strip_first, 2.0f, self.pan_.y, 8.0f);
                if (top != page) {
                    page = top;
                    page_changed = true;
                    strip_scrolled = true;
                }
            } else {
                // A screen of one or two pages, fitted together so a pair is not taller than the
                // canvas: spread-h lays the pair out sideways, spread-v stacks it.
                std::vector<ImVec2> natural;
                for (const Texture& t : visible) {
                    natural.emplace_back(static_cast<float>(t.width), static_cast<float>(t.height));
                }
                const ImVec2 extent = screen_extent(natural, self.mode_);
                const float base = fit_scale(self.fit_, extent.x, extent.y, avail.x, avail.y);
                const float scale = base * self.zoom_;
                const float gap = is_spread(self.mode_) ? 4.0f : 0.0f;
                const float pair_gap = gap * static_cast<float>(visible.size() - 1);
                const bool vertical = self.mode_ == ReadMode::SpreadV;
                const ImVec2 draw_size(extent.x * scale + (vertical ? 0.0f : pair_gap),
                                       extent.y * scale + (vertical ? pair_gap : 0.0f));
                pan_max = pan_max_y(draw_size.y, avail.y);
                // Wheel and arrows share one bound and one sign convention: pan.y is the page
                // top offset, so a positive step (a wheel notch down, an ArrowDown) goes negative.
                self.pan_target_.y = vertical_pan_step(self.pan_target_.y, pan_max, -wheel_dy);
                self.pan_target_ = clamp_pan(self.pan_target_, draw_size.x, draw_size.y, avail.x, avail.y);
                self.pan_ = clamp_pan(self.pan_, draw_size.x, draw_size.y, avail.x, avail.y);

                const float left = origin.x + avail.x * 0.5f + self.pan_.x - draw_size.x * 0.5f;
                const float top = draw_size.y > avail.y ? self.pan_.y : (avail.y - draw_size.y) * 0.5f;
                float x = left;
                float y = origin.y + top;
                // rtl reads right-to-left: the first page of a horizontal pair sits on the right.
                std::vector<Texture> ordered = visible;
                if (self.mode_ == ReadMode::SpreadH && self.direction_ == Direction::Rtl && ordered.size() == 2) {
                    std::swap(ordered[0], ordered[1]);
                }
                for (const Texture& t : ordered) {
                    const float w = static_cast<float>(t.width) * scale;
                    const float h = static_cast<float>(t.height) * scale;
                    if (vertical) {
                        // Pages of a vertical pair are centred on each other, not left-aligned.
                        const float px = left + (draw_size.x - w) * 0.5f;
                        draw->AddImage(static_cast<ImTextureID>(t.id), ImVec2(px, y), ImVec2(px + w, y + h));
                        y += h + gap;
                    } else {
                        draw->AddImage(static_cast<ImTextureID>(t.id), ImVec2(x, y + (draw_size.y - h) * 0.5f),
                                       ImVec2(x + w, y + (draw_size.y - h) * 0.5f + h));
                        x += w + gap;
                    }
                }
            }
            ImGui::Dummy(avail);
        }
    }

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

}

