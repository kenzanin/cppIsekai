#pragma once

#include "app_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief How the reader canvas scales a page into the available area.
 */
enum class FitMode {
    Width,
    Height,
    Original,
};

/**
 * \brief Base scale that fits a page into the canvas under the given fit mode.
 */
[[nodiscard]] inline float fit_scale(FitMode mode, float tex_w, float tex_h, float avail_w, float avail_h) {
    if (tex_w <= 0.0f || tex_h <= 0.0f || avail_w <= 0.0f || avail_h <= 0.0f) {
        return 1.0f;
    }
    switch (mode) {
    case FitMode::Width:
        return avail_w / tex_w;
    case FitMode::Height:
        return avail_h / tex_h;
    case FitMode::Original:
        break;
    }
    return 1.0f;
}

/**
 * \brief Pan offset bounded so the page never leaves the canvas.
 *
 * Both components are the page's top-left offset from its anchor: x from the canvas centre, y from
 * the canvas top. A page taller than the canvas therefore spans 0 (top edge visible) down to
 * -(draw_h - avail_h) (bottom edge visible), so it opens at its top and scrolls through to the end
 * like the web reader instead of only showing its first slice.
 */
[[nodiscard]] inline ImVec2 clamp_pan(ImVec2 pan, float draw_w, float draw_h, float avail_w, float avail_h) {
    const float max_x = std::max(0.0f, (draw_w - avail_w) * 0.5f);
    const float max_y = std::max(0.0f, draw_h - avail_h);
    return ImVec2(std::clamp(pan.x, -max_x, max_x), std::clamp(pan.y, -max_y, 0.0f));
}

/**
 * \brief Tap zone for an x offset inside the canvas: -1 previous page, 0 toggle chrome, 1 next.
 *
 * Mirrors the three fixed tap zones of the web reader (`templates/reader.mustache`).
 */
[[nodiscard]] inline int page_third(float x, float avail_w) {
    if (avail_w <= 0.0f) {
        return 0;
    }
    const float third = avail_w / 3.0f;
    if (x < third) {
        return -1;
    }
    return x >= 2.0f * third ? 1 : 0;
}

/**
 * \brief Pan offset that keeps the point under the cursor fixed across a zoom step.
 *
 * \param cursor_from_anchor Cursor offset from the canvas centre in x and from the page top in y
 *        (the anchoring `clamp_pan` and the draw code use).
 */
[[nodiscard]] inline ImVec2 zoom_anchored_pan(ImVec2 pan, ImVec2 cursor_from_anchor, float old_scale,
                                             float new_scale) {
    if (old_scale <= 0.0f) {
        return pan;
    }
    const float ratio = new_scale / old_scale;
    return ImVec2(cursor_from_anchor.x - (cursor_from_anchor.x - pan.x) * ratio,
                  cursor_from_anchor.y - (cursor_from_anchor.y - pan.y) * ratio);
}

/**
 * \brief Frame-rate independent easing factor for one frame: `1 - exp(-rate * dt)`.
 *
 * Exponential easing keeps the same feel at any frame rate and never overshoots, so the value
 * always ends exactly on the target instead of oscillating around it.
 */
[[nodiscard]] inline float ease_factor(float dt, float rate) {
    if (dt <= 0.0f) {
        return 1.0f;
    }
    return 1.0f - std::exp(-rate * dt);
}

/**
 * \brief Move `value` a fraction `k` toward `target`, snapping once within `eps`.
 */
[[nodiscard]] inline float smooth_to(float value, float target, float k, float eps) {
    return std::fabs(target - value) <= eps ? target : value + (target - value) * k;
}

/**
 * \brief Per-frame easing step for the reader's smooth scroll/zoom.
 *
 * The dt is clamped because an event-driven loop reports the whole idle gap as one frame: unclamped,
 * the first wheel notch after a pause would ease in a single step and look like a jump. The 0.3 cap
 * keeps that first post-idle frame from covering half the distance on its own.
 */
[[nodiscard]] inline float ease_step(float dt) {
    return std::min(ease_factor(std::min(dt, 1.0f / 30.0f), 18.0f), 0.3f);
}

/** One chapter option for the reader's chapter dropdown (GET /api/chapters). */
struct ChapterOption {
    std::string id;
    double number = 0.0;
    std::string title;
};

/**
 * \brief One chapter payload from GET /api/pages: ordered page paths plus chapter navigation.
 */
struct ReaderViewPages {
    std::vector<std::string> pages;
    std::string ch_id;
    std::string prev_ch_id;
    std::string next_ch_id;
    double prev_ch = 0.0;
    double next_ch = 0.0;
};

/**
 * \brief Parse a GET /api/pages body into ordered page paths and chapter navigation.
 */
[[nodiscard]] inline bool parse_reader_pages(const std::string& body, ReaderViewPages& out, std::string& err) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from /api/pages";
        return false;
    }
    const auto& root = parsed.get_object();
    const auto it = root.find("pages");
    if (it == root.end() || !it->second.is_array() || it->second.get_array().empty()) {
        err = json_str(root, "error", "No pages for this chapter");
        return false;
    }
    for (const auto& el : it->second.get_array()) {
        if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr) {
            out.pages.emplace_back(*s);
        }
    }
    out.ch_id = json_str(root, "ch_id");
    out.prev_ch = json_double(root, "prev_ch", 0.0);
    out.prev_ch_id = json_str(root, "prev_ch_id");
    out.next_ch = json_double(root, "next_ch", 0.0);
    out.next_ch_id = json_str(root, "next_ch_id");
    return !out.pages.empty();
}

/**
 * \brief Resume page from a GET /api/position body, or 0 when it points at another chapter.
 */
[[nodiscard]] inline int reader_resume_page(const std::string& body, double chapter_num) {
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        return 0;
    }
    const auto& root = parsed.get_object();
    if (std::fabs(json_double(root, "ch", -1.0) - chapter_num) > 1e-6) {
        return 0;
    }
    return std::max(0, json_int(root, "page", 0));
}

/** \brief Reading direction; rtl mirrors arrows and tap zones. */
enum class Direction { Ltr, Rtl };

/** \brief Page modes the OpenGL reader can draw. */
enum class ReadMode { Paged, Spread };

[[nodiscard]] inline const char* mode_string(ReadMode mode) { return mode == ReadMode::Spread ? "spread" : "paged"; }

[[nodiscard]] inline ReadMode parse_mode(const std::string& token) {
    return token == "spread" ? ReadMode::Spread : ReadMode::Paged;
}

/** \brief True when a chapter uses the page grid instead of the dropdown. */
[[nodiscard]] inline bool uses_page_grid(int page_count) { return page_count > 0 && page_count <= 24; }

/** \brief Keyboard page target; home/end are absolute, others step in reading order. */
[[nodiscard]] inline int key_page_target(bool right, bool page_down, bool page_up, bool home, bool end, bool shift,
                                        int page, int page_count, Direction direction) {
    if (page_count <= 0) {
        return page;
    }
    if (home) {
        return 1;
    }
    if (end) {
        return page_count;
    }
    const int arrow_fwd = direction == Direction::Rtl ? -1 : 1;
    if (right) {
        return std::clamp(page + (page_down ? 1 : arrow_fwd), 1, page_count);
    }
    if (page_up) {
        return std::clamp(page - 1, 1, page_count);
    }
    if (page_down) {
        return std::clamp(page + 1, 1, page_count);
    }
    return std::clamp(page + (shift ? -1 : 1), 1, page_count);
}

[[nodiscard]] inline const char* direction_string(Direction d) { return d == Direction::Rtl ? "rtl" : "ltr"; }

/** \brief Encode DGUI fit + zoom factor as the web zoom token (fit-w/fit-h/1/custom:NN). */
[[nodiscard]] inline std::string zoom_token(FitMode fit, float zoom) {
    if (fit == FitMode::Width) { return "fit-w"; }
    if (fit == FitMode::Height) { return "fit-h"; }
    if (zoom == 1.0f) { return "1"; }
    return "custom:" + std::to_string(static_cast<int>(zoom * 100.0f + 0.5f));
}

/**
 * \brief Reader-remembered prefs parsed from a GET /api/position body; defaults when absent.
 */
struct ReaderPrefs {
    Direction direction = Direction::Ltr;
    ReadMode mode = ReadMode::Paged;
    FitMode fit = FitMode::Width;
    float zoom = 1.0f;
};

[[nodiscard]] inline ReaderPrefs reader_resume_prefs(const std::string& body, double chapter_num) {
    ReaderPrefs prefs;
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        return prefs;
    }
    const auto& root = parsed.get_object();
    if (std::fabs(json_double(root, "ch", -1.0) - chapter_num) > 1e-6) {
        return prefs;
    }
    if (json_str(root, "direction") == "rtl") {
        prefs.direction = Direction::Rtl;
    }
    prefs.mode = parse_mode(json_str(root, "mode")); 
    const std::string z = json_str(root, "zoom");
    if (z == "fit-h") {
        prefs.fit = FitMode::Height;
    } else if (z.rfind("custom:", 0) == 0) {
        prefs.fit = FitMode::Original;
        try {
            prefs.zoom = std::max(0.25f, std::min(4.0f, std::stof(z.substr(7)) / 100.0f));
        } catch (const std::exception&) {
            prefs.zoom = 1.0f;
        }
    } else if (z == "1" || z == "original") {
        prefs.fit = FitMode::Original;
        prefs.zoom = 1.0f;
    }
    return prefs;
}

/**
 * \brief Manga reader view backed by GET /api/pages, GET /api/position, and POST /reader/position.
 *
 * Pages arrive as host-rendered /cache/img paths and are fetched through TextureCache; the
 * page list already carries the prev/next chapter ids, so chapter switching needs no extra call.
 */
class ReaderView {
public:
    /**
     * \brief Render the reader toolbar, page canvas, and page bar; load/save position as needed.
     */
    void render(AppState& state);

    /**
     * \brief True while the smooth scroll/zoom animation still has ground to cover.
     *
     * The event-driven loop uses this to keep asking for frames (`glfwWaitEventsTimeout`) until the
     * canvas settles, then goes back to sleeping on `glfwWaitEvents`.
     */
    [[nodiscard]] bool animating() const;

private:
    void load(AppState& state, ReaderTarget target, bool resume, std::uint64_t gen);
    void save_position(const HttpClient& client, const ReaderTarget& target, const std::string& ch_id, int page,
                       std::uint64_t gen);
    void go_to_chapter(AppState& state, double number, const std::string& chapter_id);
    void ensure_chapters(AppState& state, const ReaderTarget& target);

    mutable std::mutex mutex_;
    std::uint64_t gen_ = 0;
    std::string loaded_key_;
    bool resume_next_ = true;
    bool loading_ = false;
    bool saving_ = false;
    bool mark_library_dirty_ = false;
    std::string error_;
    std::vector<std::string> pages_;
    std::string ch_id_;
    std::string prev_ch_id_;
    std::string next_ch_id_;
    double prev_ch_ = 0.0;
    std::vector<ChapterOption> chapters_;
    std::string chapters_key_;
    double next_ch_ = 0.0;
    int page_ = 1;
    int saved_page_ = 0;
    int pending_page_ = 0;
    FitMode fit_ = FitMode::Width;
    Direction direction_ = Direction::Ltr;
    ReadMode mode_ = ReadMode::Paged;
    float zoom_ = 1.0f;
    ImVec2 pan_{};
    // Animated values chase these targets: input moves the target so a wheel notch, a zoom step, and
    // a ctrl+wheel anchor are all interpolated instead of jumping.
    float zoom_target_ = 1.0f;
    ImVec2 pan_target_{};
    bool chrome_ = true;
    BackgroundWorker worker_;
};

} // namespace dgui
