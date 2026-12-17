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
        has_online_update_ = true;
        last_online_ = resp.status > 0;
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
        pair_anchor_ = page_;
        webtoon_first_ = 0;
        webtoon_jump_ = true;
        done_ = false;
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
        if (!take_reply(saving_, gen, gen_)) {
            return;
        }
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
    auto back_to_detail = [&] {
        {
            std::lock_guard lock(mutex_);
            done_ = false;
        }
        if (state.selected_manga.plugin != target.plugin || state.selected_manga.id != target.id) {
            state.open_detail(target.plugin, target.id, target.title);
        } else {
            state.active_view = View::Detail;
        }
    };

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
            back_to_detail();
        }

        // ---- chrome row 2: view settings (left) | progress (center) | chapter nav (right) ----
        // Web-parity mode tokens, in the Web reader order.
        const char* modes[] = {"webtoon", "paged", "spread-h", "spread-v"};
        int mode_index = static_cast<int>(mode_);
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::Combo("##mode", &mode_index, modes, 4)) {
            mode_ = static_cast<ReadMode>(mode_index);
            // Entering a spread anchors the pairing at the open page (Web pairFrom).
            pair_anchor = page;
            pending_page = page;
            {
                std::lock_guard lock(mutex_);
                webtoon_jump_ = true;
            }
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

        // Progress is centered so the eye lands there first when turning pages. A spread shows the
        // pair it covers, like the Web reader's "p 4-5 / 30".
        char prog_buf[64];
        if (is_spread(mode_) && view.last > view.first) {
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

    auto draw_centered_text = [&](const char* text) {
        const ImVec2 size = ImGui::CalcTextSize(text);
        draw->AddText(ImVec2(origin.x + (avail.x - size.x) * 0.5f, origin.y + (avail.y - size.y) * 0.5f),
                      IM_COL32(150, 150, 165, 255), text);
    };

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

    bool page_changed = false;
    bool strip_scrolled = false; // a webtoon scroll moved the position, not a page jump
    // Vertical pan bound of the current screen, read by the arrow keys (REQ-DGUI-48).
    float pan_max = 0.0f;
    // Wheel delta held back for the paged branch, where the bound is known.
    float wheel_dy = 0.0f;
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
                go_to_chapter(state, next_ch, next_ch_id);
            } else if (at_title_end(page_count, view.last, false)) {
                {
                    std::lock_guard lock(mutex_);
                    done_ = true;
                }
                glfwPostEmptyEvent();
            }
        } else if (!prev_ch_id.empty()) {
            go_to_chapter(state, prev_ch, prev_ch_id);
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
            chrome_ = !chrome_;
            glfwPostEmptyEvent(); // the toolbar was already drawn this frame
        } else {
            turn(direction_ == Direction::Rtl ? -zone : zone); // rtl mirrors tap zones
        }
    }

    if (done) {
        draw_centered_text("Done - this was the last page of the last chapter.");
    } else if (is_loading) {
        draw_centered_text("Loading chapter...");
    } else if (!error.empty()) {
        draw_centered_text(error.c_str());
    } else if (page_count == 0) {
        draw_centered_text("No pages.");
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
        if (mode_ == ReadMode::Webtoon) {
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
            if (failed && failed_shown_ != first) {
                failed_shown_ = first;
                if (!chrome_) {
                    chrome_ = true;
                    glfwPostEmptyEvent();
                }
            }
            draw_centered_text(failed ? "Page image failed to load" : "Loading page...");
            ImGui::Dummy(avail);
        } else {
            const bool hovered = ImGui::IsWindowHovered();
            const float k = ease_step(io.DeltaTime);

            // Wheel scrolls a webtoon strip; in the other modes it pans an overflowing page and
            // ctrl+wheel zooms. Dragging always pans directly (an eased drag would trail the cursor).
            if (hovered && io.MouseWheel != 0.0f) {
                if (io.KeyCtrl) {
                    const float base = fit_scale(fit_, visible.front().width ? static_cast<float>(visible.front().width) : 0.0f,
                                                 static_cast<float>(visible.front().height), avail.x, avail.y);
                    const float old_target = zoom_target_;
                    zoom_target_ = std::clamp(zoom_target_ * std::pow(1.15f, io.MouseWheel), 0.1f, 10.0f);
                    pan_target_ = zoom_anchored_pan(
                        pan_target_,
                        ImVec2(io.MousePos.x - (origin.x + avail.x * 0.5f), io.MousePos.y - origin.y),
                        base * old_target, base * zoom_target_);
                } else if (mode_ == ReadMode::Webtoon) {
                    pan_target_.y += io.MouseWheel * 60.0f;
                } else {
                    wheel_dy = io.MouseWheel * 60.0f;
                }
            }
            if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                const ImVec2 delta = io.MouseDelta;
                pan_.x += delta.x;
                pan_.y += delta.y;
                pan_target_.x += delta.x;
                pan_target_.y += delta.y;
            }
            zoom_ = smooth_to(zoom_, zoom_target_, k, 0.001f);
            pan_ = ImVec2(smooth_to(pan_.x, pan_target_.x, k, 0.4f), smooth_to(pan_.y, pan_target_.y, k, 0.4f));

            if (mode_ == ReadMode::Webtoon) {
                // A strip is taller than the canvas by design, so pan.y is a document offset clamped
                // against the strip, not the canvas: wheel/drag scroll it and the topmost row that is
                // still visible becomes the reading position (what the Web reader saves).
                std::vector<ImVec2> natural;
                for (const Texture& t : strip) {
                    natural.emplace_back(static_cast<float>(t.width), static_cast<float>(t.height));
                }
                const float strip_w = fit_ == FitMode::Width ? avail.x : std::max(avail.x, natural.empty() ? avail.x : natural.front().x * zoom_);
                const std::vector<float> rows = strip_rows(natural, strip_w * zoom_);
                const float total_h = strip_height(rows, 2.0f);
                // The window slides with the reading position: correct the pan by exactly the rows
                // that entered or left it, so the strip scrolls continuously instead of jumping a
                // whole row whenever the first page of the window changes.
                pan_.y = webtoon_slide_pan(pan_.y, webtoon_rows_, webtoon_first_, rows, strip_first, 2.0f);
                pan_target_.y = webtoon_slide_pan(pan_target_.y, webtoon_rows_, webtoon_first_, rows, strip_first, 2.0f);
                webtoon_rows_ = rows;
                webtoon_first_ = strip_first;
                pan_.y = clamp_strip_pan(pan_.y, total_h, avail.y);
                // The target carries the scroll intent: overwriting it with the eased value would
                // throw away the rest of every wheel notch and make the strip creep in tiny steps.
                pan_target_.y = clamp_strip_pan(pan_target_.y, total_h, avail.y);
                float y = origin.y + pan_.y;
                const float x = origin.x + (avail.x - strip_w * zoom_) * 0.5f;
                for (std::size_t i = 0; i < strip.size(); ++i) {
                    draw->AddImage(static_cast<ImTextureID>(strip[i].id), ImVec2(x, y),
                                   ImVec2(x + strip_w * zoom_, y + rows[i]));
                    y += rows[i] + 2.0f;
                }
                const int top = webtoon_top_page(rows, strip_first, 2.0f, pan_.y, 8.0f);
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
                const ImVec2 extent = screen_extent(natural, mode_);
                const float base = fit_scale(fit_, extent.x, extent.y, avail.x, avail.y);
                const float scale = base * zoom_;
                const float gap = is_spread(mode_) ? 4.0f : 0.0f;
                const float pair_gap = gap * static_cast<float>(visible.size() - 1);
                const bool vertical = mode_ == ReadMode::SpreadV;
                const ImVec2 draw_size(extent.x * scale + (vertical ? 0.0f : pair_gap),
                                       extent.y * scale + (vertical ? pair_gap : 0.0f));
                pan_max = pan_max_y(draw_size.y, avail.y);
                // Wheel and arrows share one bound and one sign convention: pan.y is the page
                // top offset, so a positive step (a wheel notch down, an ArrowDown) goes negative.
                pan_target_.y = vertical_pan_step(pan_target_.y, pan_max, -wheel_dy);
                pan_target_ = clamp_pan(pan_target_, draw_size.x, draw_size.y, avail.x, avail.y);
                pan_ = clamp_pan(pan_, draw_size.x, draw_size.y, avail.x, avail.y);

                const float left = origin.x + avail.x * 0.5f + pan_.x - draw_size.x * 0.5f;
                const float top = draw_size.y > avail.y ? pan_.y : (avail.y - draw_size.y) * 0.5f;
                float x = left;
                float y = origin.y + top;
                // rtl reads right-to-left: the first page of a horizontal pair sits on the right.
                std::vector<Texture> ordered = visible;
                if (mode_ == ReadMode::SpreadH && direction_ == Direction::Rtl && ordered.size() == 2) {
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
            back_to_detail();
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
                                     page_count, mode_, direction_);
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
            if (mode_ == ReadMode::Webtoon) {
                pan_target_.y -= step; // pan.y is the strip offset: moving down lowers it
            } else {
                const ArrowStep moved = arrow_step(pan_target_.y, pan_max, step, false);
                pan_target_.y = moved.pan_y;
                if (moved.turn) {
                    turn(down ? 1 : -1);
                }
            }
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
        back_to_detail();
    }
    ImGui::EndChild();

    // ---- page bar ----
    if (chrome_) {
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
        if (is_spread(mode_) && view.last > view.first) {
            ImGui::TextColored(dgui::colors::kText, "p %d-%d / %d", view.first, view.last, page_count);
        } else {
            ImGui::TextColored(dgui::colors::kText, "%d / %d", page, page_count);
        }
        ImGui::SameLine();
        if (at_end && !next_ch_id.empty()) {
            // The end of a chapter is the one place the reader should offer the next one outright.
            if (ImGui::Button("Next Chapter")) {
                go_to_chapter(state, next_ch, next_ch_id);
            }
        } else if (at_end && page_count > 0) {
            if (ImGui::Button("Finish")) {
                {
                    std::lock_guard lock(mutex_);
                    done_ = true;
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

    // End-of-title notice: the Web reader's "Done" overlay, with a way back to the detail page.
    if (done) {
        ImGui::Separator();
        ImGui::TextColored(dgui::colors::kAccent, "Done - you finished the last chapter.");
        ImGui::SameLine();
        if (ImGui::Button("Back to Detail")) {
            back_to_detail();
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
