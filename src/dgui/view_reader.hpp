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

/** \brief How far pan.y may travel for a page of draw_h in a canvas of avail_h. */
[[nodiscard]] inline float pan_max_y(float draw_h, float avail_h) { return std::max(0.0f, draw_h - avail_h); }

/**
 * \brief pan.y after one vertical step, positive meaning further down the page.
 *
 * Same convention and bound as clamp_pan: the result stays in [-max_y, 0]. A caller that gets its
 * input back unchanged is at an edge (or the page fits) and may turn the page instead.
 */
[[nodiscard]] inline float vertical_pan_step(float pan_y, float max_y, float step) {
    return std::clamp(pan_y - step, -max_y, 0.0f);
}

/** \brief Outcome of one vertical arrow press. */
struct ArrowStep {
    float pan_y;   ///< the new pan.y (clamped, unchanged at an edge)
    bool turn;     ///< the pan had nowhere left to go, so the caller turns the page instead
};

/**
 * \brief Pan first, page at the edge -- the web reader's ArrowDown/ArrowUp contract.
 *
 * `step` is positive to move down the page. Webtoon never turns the page from a vertical arrow:
 * there pan.y is the strip offset, and paging stays on the horizontal/Page keys.
 */
[[nodiscard]] inline ArrowStep arrow_step(float pan_y, float max_y, float step, bool webtoon) {
    const float next = vertical_pan_step(pan_y, max_y, step);
    return {next, !webtoon && next == pan_y};
}

/**
 * \brief True when a mouse release counts as a tap: the drag never left ImGui's own threshold.
 *
 * `MouseDragThreshold` (6 px by default) is the bound ImGui itself uses for `IsMouseDragging`, so
 * a click with a few pixels of hand jitter still pages instead of being swallowed as a pan.
 */
[[nodiscard]] inline bool is_tap(float drag_max_distance_sqr, float drag_threshold) {
    return drag_max_distance_sqr <= drag_threshold * drag_threshold;
}

/**
 * \brief Tap zone for an x offset inside the canvas: -1 previous page, 0 toggle chrome, 1 next.
 *
 * Mirrors the web reader's three tap zones (`templates/reader.mustache`), but with a narrow centre
 * band instead of a full third: a two-page spread fills the canvas, so a third-wide centre would
 * swallow clicks on the page the user is looking at.
 */
[[nodiscard]] inline int page_third(float x, float avail_w) {
    if (avail_w <= 0.0f) {
        return 0;
    }
    if (x < avail_w * 0.45f) {
        return -1;
    }
    return x > avail_w * 0.55f ? 1 : 0;
}

/**
 * \brief True when the reader canvas must handle mouse taps.
 *
 * A chapter *load* failure leaves no page list to turn, so taps stay off. A failed *image* still
 * has its pages, so the canvas must stay navigable with the mouse (REQ-DGUI-35) instead of falling
 * back to keyboard-only, which is what happened when the tap handler lived inside the draw branch.
 */
[[nodiscard]] inline bool canvas_tap_enabled(bool loading, const std::string& error, int page_count) {
    return !loading && error.empty() && page_count > 0;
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

/** \brief Page modes the OpenGL reader can draw (Web tokens: webtoon, paged, spread-h, spread-v). */
enum class ReadMode { Webtoon, Paged, SpreadH, SpreadV };

[[nodiscard]] inline bool is_spread(ReadMode mode) {
    return mode == ReadMode::SpreadH || mode == ReadMode::SpreadV;
}

[[nodiscard]] inline const char* mode_string(ReadMode mode) {
    switch (mode) {
    case ReadMode::Webtoon:
        return "webtoon";
    case ReadMode::SpreadH:
        return "spread-h";
    case ReadMode::SpreadV:
        return "spread-v";
    case ReadMode::Paged:
        break;
    }
    return "paged";
}

[[nodiscard]] inline ReadMode parse_mode(const std::string& token) {
    if (token == "webtoon") {
        return ReadMode::Webtoon;
    }
    if (token == "spread-h") {
        return ReadMode::SpreadH;
    }
    if (token == "spread-v") {
        return ReadMode::SpreadV;
    }
    if (token == "spread") {
        return ReadMode::SpreadH; // legacy desktop token
    }
    return ReadMode::Paged;
}

/** \brief True when a chapter uses the page grid instead of the dropdown. */
[[nodiscard]] inline bool uses_page_grid(int page_count) { return page_count > 0 && page_count <= 24; }

/** \brief One screen of the reader: an inclusive, 1-based page range. */
struct ViewRange {
    int first = 1;
    int last = 1;
};

/**
 * \brief Group a chapter's pages into screens: one page per view, or pairs for the spread modes.
 *
 * Spread pairing is anchored at `anchor` (the page open when spread was entered), mirroring the Web
 * reader's `pairFrom`: pages before the anchor keep plain (1,2)(3,4) pairing so nothing is stacked
 * into one giant view, and from the anchor on, the anchor leads its own pair.
 */
[[nodiscard]] inline std::vector<ViewRange> view_ranges(int count, ReadMode mode, int anchor) {
    std::vector<ViewRange> out;
    if (count <= 0) {
        return out;
    }
    if (!is_spread(mode)) {
        for (int p = 1; p <= count; ++p) {
            out.push_back(ViewRange{p, p});
        }
        return out;
    }
    const int a = std::clamp(anchor, 1, count);
    int p = 1;
    for (; p + 1 <= a - 1; p += 2) {
        out.push_back(ViewRange{p, p + 1});
    }
    if (p <= a - 1) {
        out.push_back(ViewRange{p, a - 1});
    }
    for (p = a; p <= count; p += 2) {
        out.push_back(ViewRange{p, std::min(p + 1, count)});
    }
    return out;
}

/** \brief Index of the view holding `page` (the last view when the page is out of range). */
[[nodiscard]] inline int view_of(const std::vector<ViewRange>& ranges, int page) {
    for (std::size_t i = 0; i < ranges.size(); ++i) {
        if (page >= ranges[i].first && page <= ranges[i].last) {
            return static_cast<int>(i);
        }
    }
    return ranges.empty() ? 0 : static_cast<int>(ranges.size()) - 1;
}

/**
 * \brief Page to land on after stepping `step` screens from the view that holds `page`.
 *
 * Spreads are two pages wide, so the next screen starts at its own first page rather than two pages
 * on: the pairFrom anchor can leave a lone page before a pair (…(3,3)(4,5)), where `page + 2` would
 * jump over page 4. Returns `page` unchanged when the step leaves the chapter, which is the signal
 * to wrap into the neighbouring one.
 */
[[nodiscard]] inline int view_step(const std::vector<ViewRange>& ranges, int page, int step) {
    if (ranges.empty() || step == 0) {
        return page;
    }
    const int target = view_of(ranges, page) + step;
    if (target < 0 || target >= static_cast<int>(ranges.size())) {
        return page;
    }
    return ranges[static_cast<std::size_t>(target)].first;
}

/**
 * \brief Size of one screen of pages: a pair sits side by side in spread-h and stacked in spread-v.
 *
 * The canvas fits this box, so a vertical spread is two pages tall and one page wide -- laying it
 * out horizontally would make spread-v a copy of spread-h.
 */
[[nodiscard]] inline ImVec2 screen_extent(std::span<const ImVec2> natural, ReadMode mode) {
    ImVec2 out{0.0f, 0.0f};
    for (const ImVec2& n : natural) {
        if (mode == ReadMode::SpreadV) {
            out.x = std::max(out.x, n.x);
            out.y += n.y;
        } else {
            out.x += n.x;
            out.y = std::max(out.y, n.y);
        }
    }
    return out;
}

/**
 * \brief Pan that keeps a webtoon strip still when its drawn window slides to a new first page.
 *
 * The strip is drawn from `pan.y` relative to the window's first row, so shifting the window moves
 * every row on screen unless the pan is corrected by exactly the rows that entered or left it:
 * scrolling down adds the rows that scrolled out above (old window), scrolling up subtracts the
 * rows that were prepended (new window, whose heights are only known once it is built).
 */
[[nodiscard]] inline float webtoon_slide_pan(float pan, std::span<const float> old_rows, int old_first,
                                            std::span<const float> new_rows, int new_first, float gap) {
    if (old_first == 0 || old_first == new_first) {
        return pan;
    }
    if (new_first > old_first) {
        const std::size_t drop = static_cast<std::size_t>(new_first - old_first);
        for (std::size_t i = 0; i < drop && i < old_rows.size(); ++i) {
            pan += old_rows[i] + gap;
        }
    } else {
        const std::size_t prepend = static_cast<std::size_t>(old_first - new_first);
        for (std::size_t i = 0; i < prepend && i < new_rows.size(); ++i) {
            pan -= new_rows[i] + gap;
        }
    }
    return pan;
}

/** \brief Row heights of a webtoon strip: every page is drawn at `width`, keeping its aspect. */
[[nodiscard]] inline std::vector<float> strip_rows(std::span<const ImVec2> natural, float width) {
    std::vector<float> rows;
    rows.reserve(natural.size());
    for (const ImVec2& n : natural) {
        rows.push_back(n.x > 0.0f ? width * (n.y / n.x) : width);
    }
    return rows;
}

/** \brief Total strip height including the gap between rows. */
[[nodiscard]] inline float strip_height(std::span<const float> rows, float gap) {
    float total = 0.0f;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        total += rows[i] + (i + 1 < rows.size() ? gap : 0.0f);
    }
    return total;
}

/** \brief Clamp a strip offset so the first and last row can both be reached. */
[[nodiscard]] inline float clamp_strip_pan(float pan_y, float total_h, float avail_h) {
    return std::clamp(pan_y, -std::max(0.0f, total_h - avail_h), 0.0f);
}

/**
 * \brief First page of a webtoon strip that is still meaningfully visible at the canvas top.
 *
 * Mirrors the Web reader's scroll tracking: the reading position is the first row whose bottom edge
 * has not yet scrolled past `threshold` (a small band under the canvas top).
 */
[[nodiscard]] inline int webtoon_top_page(std::span<const float> rows, int first_page, float gap, float pan_y,
                                         float threshold) {
    float offset = 0.0f;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (offset + rows[i] + pan_y > threshold) {
            return first_page + static_cast<int>(i);
        }
        offset += rows[i] + gap;
    }
    return rows.empty() ? first_page : first_page + static_cast<int>(rows.size()) - 1;
}

/** \brief True when the visible view ends the chapter. */
[[nodiscard]] inline bool chapter_end(int page_count, int view_last) { return page_count > 0 && view_last >= page_count; }

/**
 * \brief True when the reader canvas should offer its own way back to Detail.
 *
 * The chrome exit and the finished-title notice both sit at the window bottom, where a full-page
 * image or a long webtoon strip hides them. The canvas pill is reserved for the finished title:
 * the step past the last page of the last chapter. A chapter end that has a next chapter keeps
 * the reader in the flow, and the chrome "Next Chapter" button covers it.
 */
[[nodiscard]] inline bool shows_chapter_exit(bool done) { return done; }

/**
 * \brief True when stepping past the visible screen ends the title: chapter end and no next chapter.
 */
[[nodiscard]] inline bool at_title_end(int page_count, int view_last, bool has_next_chapter) {
    return chapter_end(page_count, view_last) && !has_next_chapter;
}

/**
 * \brief Pages to step for a reader key press; home/end are absolute jumps.
 *
 * Spread modes step a whole view (two pages), so arrows and Space move one screen at a time.
 */
[[nodiscard]] inline int page_delta(bool right, bool left, bool page_down, bool page_up, bool home, bool end,
                                   bool space, bool shift, int page, int page_count, ReadMode mode,
                                   Direction direction) {
    if (page_count <= 0) {
        return 0;
    }
    if (home) {
        return 1 - page;
    }
    if (end) {
        return page_count - page;
    }
    const int unit = is_spread(mode) ? 2 : 1;
    const int fwd = direction == Direction::Rtl ? -unit : unit;
    if (right) {
        return fwd;
    }
    if (left) {
        return -fwd;
    }
    if (page_down) {
        return unit;
    }
    if (page_up) {
        return -unit;
    }
    if (space) {
        return shift ? -unit : unit;
    }
    return 0;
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
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
    bool has_online_update_ = false;
    bool last_online_ = false;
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
    int pair_anchor_ = 1;
    // Webtoon strip window: first page drawn and its row heights, so sliding the window can
    // compensate the pan by the rows that left or entered (no jump under the cursor).
    int webtoon_first_ = 0;
    bool webtoon_jump_ = true;
    std::vector<float> webtoon_rows_;
    bool done_ = false;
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
    // Last failed page whose failure already forced the chrome open, so the reveal runs once.
    std::string failed_shown_;
    BackgroundWorker worker_;
};

} // namespace dgui
