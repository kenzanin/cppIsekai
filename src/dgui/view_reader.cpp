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

namespace {

/** Path segment for the `<double>` route slot: 1.0 -> "1", 1.5 -> "1.5". */
std::string chapter_path_number(double num) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.10g", num);
    return std::string(buf);
}

std::string chapter_text(double num) {
    char buf[32];
    const double rounded = std::round(num);
    if (std::fabs(num - rounded) < 1e-6) {
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(rounded));
        return std::string(buf);
    }
    std::snprintf(buf, sizeof(buf), "%.2f", num);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') {
        s.pop_back();
    }
    if (!s.empty() && s.back() == '.') {
        s.pop_back();
    }
    return s;
}

} // namespace

void ReaderView::load(AppState& state, ReaderTarget target, bool resume, std::uint64_t gen) {
    const HttpClient client = state.client;
    worker_.post([this, client, target, resume, gen] {
        int resume_page = 0;
        ReaderPrefs prefs;
        if (resume) {
            const HttpResponse pos =
                client.get("/api/position/" + url_encode(target.plugin) + "/" + url_encode(target.id));
            if (pos.ok()) {
                resume_page = reader_resume_page(pos.body, target.chapter_num);
                prefs = reader_resume_prefs(pos.body, target.chapter_num);
            }
        }
        std::string path = "/api/pages/" + url_encode(target.plugin) + "/" + url_encode(target.id) + "/" +
                           chapter_path_number(target.chapter_num);
        if (!target.chapter_id.empty()) {
            path += "?ch_id=" + url_encode(target.chapter_id);
        }
        const HttpResponse resp = client.get(path);

        ReaderViewPages parsed;
        std::string err;
        const bool ok = resp.ok() && parse_reader_pages(resp.body, parsed, err);
        if (!ok && err.empty()) {
            err = resp.status == 0 ? std::string("Daemon offline or unreachable")
                                   : "HTTP " + std::to_string(resp.status) + " from /api/pages";
        }

        std::lock_guard lock(mutex_);
        if (gen != gen_) {
            return;
        }
        loading_ = false;
        if (!ok) {
            error_ = err;
            return;
        }
        error_.clear();
        pages_ = std::move(parsed.pages);
        ch_id_ = parsed.ch_id;
        prev_ch_ = parsed.prev_ch;
        prev_ch_id_ = parsed.prev_ch_id;
        next_ch_ = parsed.next_ch;
        next_ch_id_ = parsed.next_ch_id;
        const int last = static_cast<int>(pages_.size());
        page_ = std::clamp(resume_page > 0 ? resume_page : 1, 1, last);
        // Restore remembered prefs (no save triggered; they match what is stored).
        direction_ = prefs.direction;
        mode_ = prefs.mode;
        fit_ = prefs.fit;
        zoom_ = prefs.zoom;
        zoom_target_ = prefs.zoom;
        // Opening a chapter IS a read position (page 1 included): without this, reading
        // ch2 p1 and leaving never writes, and Continue keeps pointing at the previous
        // chapter the user had paged through. Idempotent when it equals the stored row.
        pending_page_ = page_;
        saved_page_ = 0;
        zoom_ = 1.0f;
        pan_ = ImVec2(0.0f, 0.0f);
    });
}

void ReaderView::save_position(const HttpClient& client, const ReaderTarget& target, const std::string& ch_id, int page,
                               std::uint64_t gen) {
    // render-thread fields; read on the render thread before posting (no extra lock).
    const std::string dir = direction_string(direction_);
    const std::string mode = mode_string(mode_);
    const std::string zoom = zoom_token(fit_, zoom_);
    worker_.post([this, client, target, ch_id, page, gen, dir, mode, zoom] {
        reader_ui::PositionRequest req;
        req.plugin = target.plugin;
        req.manga = target.id;
        req.chapter = ch_id;
        req.page = page;
        req.chapter_number = target.chapter_num;
        req.direction = dir;
        req.mode = mode;
        req.zoom = zoom;
        std::string body;
        if (glz::write_json(req, body) != glz::error_code::none) {
            return;
        }
        const HttpResponse resp = client.post_json("/reader/position", body);
        std::lock_guard lock(mutex_);
        if (gen != gen_) {
            return;
        }
        saving_ = false;
        if (resp.ok()) {
            saved_page_ = page;
            mark_library_dirty_ = true;
        }
    });
}

void ReaderView::ensure_chapters(AppState& state, const ReaderTarget& target) {
    const std::string key = target.plugin + '|' + target.id;
    {
        std::lock_guard lock(mutex_);
        if (chapters_key_ == key) {
            return;
        }
        chapters_key_ = key;
        chapters_.clear();
    }
    const HttpClient client = state.client;
    worker_.post([this, client, target, key] {
        const HttpResponse resp =
            client.get("/api/chapters/" + url_encode(target.plugin) + "/" + url_encode(target.id));
        std::vector<ChapterOption> opts;
        if (resp.ok()) {
            glz::generic parsed;
            if (glz::read_json(parsed, resp.body) == glz::error_code::none && parsed.is_object()) {
                const auto& root = parsed.get_object();
                if (const auto it = root.find("data"); it != root.end() && it->second.is_array()) {
                    for (const auto& el : it->second.get_array()) {
                        if (!el.is_object()) {
                            continue;
                        }
                        const auto& o = el.get_object();
                        ChapterOption c;
                        c.id = json_str(o, "id");
                        c.number = json_double(o, "number", 0.0);
                        c.title = json_str(o, "title");
                        if (!c.id.empty()) {
                            opts.push_back(std::move(c));
                        }
                    }
                }
            }
        }
        std::lock_guard lock(mutex_);
        if (chapters_key_ == key) {
            chapters_ = std::move(opts);
        }
    });
}

void ReaderView::go_to_chapter(AppState& state, double number, const std::string& chapter_id) {
    resume_next_ = false;
    state.open_reader(state.reader_target.plugin, state.reader_target.id, number, chapter_id,
                      state.reader_target.title);
}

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
    int saved_page = 0;
    int pending_page = 0;
    {
        std::lock_guard lock(mutex_);
        if (mark_library_dirty_) {
            mark_library_dirty_ = false;
            state.library_dirty = true;
            state.position_dirty = true;
        }
        if (key != loaded_key_) {
            loaded_key_ = key;
            ++gen_;
            loading_ = true;
            error_.clear();
            pages_.clear();
            ch_id_.clear();
            prev_ch_id_.clear();
            next_ch_id_.clear();
            prev_ch_ = 0.0;
            next_ch_ = 0.0;
            page_ = 1;
            saved_page_ = 0;
            pending_page_ = 0;
            zoom_ = 1.0f;
            zoom_target_ = 1.0f;
            pan_ = ImVec2(0.0f, 0.0f);
            pan_target_ = ImVec2(0.0f, 0.0f);
            trigger = true;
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

    // ---- chrome row 1: identity (what am I reading) + the single exit ----
    if (chrome_) {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.1f);
        ImGui::TextColored(dgui::colors::kText, "%s", title.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("·  Ch. %s", chapter_label.c_str());

        const float exit_w = button_run_width({"< Detail"});
        right_align(exit_w);
        if (ImGui::Button("< Detail")) {
            // Coming from the library grid skips Detail, so select this manga before switching:
            // Detail keys its load on selected_manga and would otherwise say "No manga selected".
            if (state.selected_manga.plugin != target.plugin || state.selected_manga.id != target.id) {
                state.open_detail(target.plugin, target.id, target.title);
            } else {
                state.active_view = View::Detail;
            }
        }

        // ---- chrome row 2: view settings (left) | progress (center) | chapter nav (right) ----
        const char* modes[] = {"Paged", "Spread"};
        int mode_index = mode_ == ReadMode::Spread ? 1 : 0;
        ImGui::SetNextItemWidth(90.0f);
        if (ImGui::Combo("##mode", &mode_index, modes, 2)) {
            mode_ = mode_index == 1 ? ReadMode::Spread : ReadMode::Paged;
            pending_page = page;
        }
        ImGui::SameLine();
        if (ImGui::Button("-")) {
            zoom_target_ = std::max(0.1f, zoom_target_ / 1.15f);
        }
        ImGui::SameLine();
        const char* presets[] = {"Fit W", "Fit H", "1:1", "Custom %"};
        int preset = fit_ == FitMode::Width ? 0 : (fit_ == FitMode::Height ? 1 : 2);
        // Without an explicit width ImGui sizes a combo at 65% of the window and pushes
        // everything after it (chapter dropdown, Detail button) off the right edge.
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::Combo("##preset", &preset, presets, 4)) {
            fit_ = preset == 0 ? FitMode::Width : (preset == 1 ? FitMode::Height : FitMode::Original);
            pending_page = page;
            zoom_target_ = preset == 2 ? 1.0f : zoom_target_;
            pan_ = ImVec2(0.0f, 0.0f);
            pan_target_ = ImVec2(0.0f, 0.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("+")) {
            zoom_target_ = std::min(10.0f, zoom_target_ * 1.15f);
        }
        ImGui::SameLine();
        const char* dirs[] = {"ltr", "rtl"};
        int dir_index = direction_ == Direction::Rtl ? 1 : 0;
        ImGui::SetNextItemWidth(70.0f);
        if (ImGui::Combo("##direction", &dir_index, dirs, 2)) {
            direction_ = dir_index == 1 ? Direction::Rtl : Direction::Ltr;
            pending_page = page;
        }

        // Progress is centered so the eye lands there first when turning pages.
        char prog_buf[48];
        std::snprintf(prog_buf, sizeof(prog_buf), "%d / %d", page, page_count);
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
                        go_to_chapter(state, c.number, c.id);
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
            go_to_chapter(state, prev_ch, prev_ch_id);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(next_ch_id.empty());
        if (ImGui::Button("Next Ch")) {
            go_to_chapter(state, next_ch, next_ch_id);
        }
        ImGui::EndDisabled();

        ImGui::Separator();
    }

    // ---- canvas ----
    // Reserve the page bar's row so the bar is not pushed off the bottom edge.
    const float bar_h = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("ReaderCanvas", ImVec2(0.0f, chrome_ ? -bar_h : 0.0f), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    Texture tex;
    if (page_count > 0) {
        // Window around the visible page: TextureCache de-duplicates in flight work.
        for (int i = std::max(1, page - 2); i <= std::min(page_count, page + 3); ++i) {
            const Texture candidate = state.textures.get(pages[static_cast<std::size_t>(i - 1)]);
            if (i == page) {
                tex = candidate;
            }
        }
    }

    auto draw_centered_text = [&](const char* text) {
        const ImVec2 size = ImGui::CalcTextSize(text);
        draw->AddText(ImVec2(origin.x + (avail.x - size.x) * 0.5f, origin.y + (avail.y - size.y) * 0.5f),
                      IM_COL32(150, 150, 165, 255), text);
    };

    bool page_changed = false;
    // Page turn shared by the keyboard and the canvas tap zones: step inside the chapter and wrap
    // into the neighbouring one at the edges.
    auto turn = [&](int step) {
        if (step > 0) {
            if (page < page_count) {
                page += 1;
                page_changed = true;
            } else if (!next_ch_id.empty()) {
                go_to_chapter(state, next_ch, next_ch_id);
            }
        } else if (page > 1) {
            page -= 1;
            page_changed = true;
        } else if (!prev_ch_id.empty()) {
            go_to_chapter(state, prev_ch, prev_ch_id);
        }
    };
    if (is_loading) {
        draw_centered_text("Loading chapter...");
    } else if (!error.empty()) {
        draw_centered_text(error.c_str());
    } else if (page_count == 0) {
        draw_centered_text("No pages.");
    } else if (!tex.valid()) {
        const bool failed = state.textures.is_failed(pages[static_cast<std::size_t>(page - 1)]);
        draw_centered_text(failed ? "Page image failed to load" : "Loading page...");
    } else {
        const float tex_w = static_cast<float>(tex.width);
        const float tex_h = static_cast<float>(tex.height);
        const float base = fit_scale(fit_, tex_w, tex_h, avail.x, avail.y);

        ImGuiIO& io = ImGui::GetIO();
        const bool hovered = ImGui::IsWindowHovered();
        const ImVec2 center(origin.x + avail.x * 0.5f, origin.y); // x centred, y anchored at the page top
        if (hovered && io.MouseWheel != 0.0f) {
            if (io.KeyCtrl) {
                const float old_target = zoom_target_;
                zoom_target_ = std::clamp(zoom_target_ * std::pow(1.15f, io.MouseWheel), 0.1f, 10.0f);
                // Anchor the target pan (not the on-screen pan): the eased frame lands on it exactly.
                pan_target_ = zoom_anchored_pan(pan_target_, ImVec2(io.MousePos.x - center.x, io.MousePos.y - center.y),
                                                base * old_target, base * zoom_target_);
            } else {
                // Plain wheel scrolls the page, like the web reader; ctrl+wheel zooms. `pan_.y` is the
                // page-top offset, so wheel-down (negative) moves the page up into the next slice.
                pan_target_.y += io.MouseWheel * 60.0f;
            }
        }
        // Drag is direct: an eased drag would trail the cursor, so both values get the delta.
        if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 delta = io.MouseDelta;
            pan_.x += delta.x;
            pan_.y += delta.y;
            pan_target_.x += delta.x;
            pan_target_.y += delta.y;
        }

        // Ease toward the targets: one rate for both so a ctrl+wheel keeps its anchor through the
        // whole animation, snapping to the exact value once close enough to stop the frames.
        const float k = ease_step(io.DeltaTime);
        zoom_ = smooth_to(zoom_, zoom_target_, k, 0.001f);
        float scale = base * zoom_;
        ImVec2 draw_size(tex_w * scale, tex_h * scale);
        pan_target_ = clamp_pan(pan_target_, draw_size.x, draw_size.y, avail.x, avail.y);
        pan_ = clamp_pan(
            ImVec2(smooth_to(pan_.x, pan_target_.x, k, 0.4f), smooth_to(pan_.y, pan_target_.y, k, 0.4f)), draw_size.x,
            draw_size.y, avail.x, avail.y);

        // Centre a page that fits; anchor an overflowing one at its top edge.
        const float top = draw_size.y > avail.y ? pan_.y : (avail.y - draw_size.y) * 0.5f;
        const ImVec2 img_min(center.x + pan_.x - draw_size.x * 0.5f, center.y + top);
        const ImVec2 img_max(img_min.x + draw_size.x, img_min.y + draw_size.y);
        draw->AddImage(static_cast<ImTextureID>(tex.id), img_min, img_max);
        ImGui::Dummy(avail);

        // Click without drag = the web reader's tap zones (a drag is a pan, not a page turn).
        if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
            io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < 16.0f) {
            const int zone = page_third(io.MousePos.x - origin.x, avail.x);
            if (zone == 0) {
                chrome_ = !chrome_;
                glfwPostEmptyEvent(); // the toolbar was already drawn this frame
            } else if (page_count > 0) {
                turn(direction_ == Direction::Rtl ? -zone : zone); // rtl mirrors tap zones
            }
        }
    }

    // Keyboard page turn mirrors the canvas tap zones (arrows and PageUp/PageDown step pages).
    if (!is_loading && error.empty() && page_count > 0 && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
        const bool right = ImGui::IsKeyPressed(ImGuiKey_RightArrow, true);
        const bool page_down = ImGui::IsKeyPressed(ImGuiKey_PageDown);
        const bool page_up = ImGui::IsKeyPressed(ImGuiKey_PageUp);
        const bool home = ImGui::IsKeyPressed(ImGuiKey_Home);
        const bool end = ImGui::IsKeyPressed(ImGuiKey_End);
        const bool space = ImGui::IsKeyPressed(ImGuiKey_Space);
        const int target_page =
            key_page_target(right, page_down, page_up, home, end, ImGui::GetIO().KeyShift, page, page_count,
                            direction_);
        if (right || page_down || page_up || home || end || space) {
            turn(space ? (ImGui::GetIO().KeyShift ? -1 : 1) : target_page - page);
        }
        // + / - zoom, 0 reset (same 1.15 step as the toolbar buttons).
        if (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)) {
            zoom_target_ = std::min(10.0f, zoom_target_ * 1.15f);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)) {
            zoom_target_ = std::max(0.1f, zoom_target_ / 1.15f);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_0) || ImGui::IsKeyPressed(ImGuiKey_Keypad0)) {
            zoom_target_ = 1.0f;
            pan_ = ImVec2(0.0f, 0.0f);
            pan_target_ = ImVec2(0.0f, 0.0f);
        }
    }
    // Escape leaves the reader (same as the Back button).
    if (!ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        if (state.selected_manga.plugin != target.plugin || state.selected_manga.id != target.id) {
            state.open_detail(target.plugin, target.id, target.title);
        } else {
            state.active_view = View::Detail;
        }
    }
    ImGui::EndChild();

    // ---- page bar ----
    if (chrome_) {
        // No title here: chrome row 1 already carries the identity, and repeating it
        // pushed the page grid past the right edge (pages 13+ were clipped).
        ImGui::BeginDisabled(page_count == 0);
        if (ImGui::Button("Prev Page") && page > 1) {
            page -= 1;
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
        ImGui::TextColored(dgui::colors::kText, "%d / %d", page, page_count);
        ImGui::SameLine();
        if (ImGui::Button("Next Page") && page < page_count) {
            page += 1;
            page_changed = true;
        }
        ImGui::EndDisabled();
        if (saved_page != 0 && saved_page != page) {
            ImGui::SameLine();
            ImGui::TextDisabled("(saved p %d)", saved_page);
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
            page_ = page;
            pending_page_ = page;
            // A new page opens at its top edge, like the web reader's fresh <img>.
            pan_ = ImVec2(0.0f, 0.0f);
            pan_target_ = ImVec2(0.0f, 0.0f);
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
