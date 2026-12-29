#pragma once

#include "view_reader_math.hpp"
#include "app_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace dgui {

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
} // namespace dgui
