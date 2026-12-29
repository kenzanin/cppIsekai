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

} // namespace dgui
