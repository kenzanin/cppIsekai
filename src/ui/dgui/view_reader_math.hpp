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
} // namespace dgui
