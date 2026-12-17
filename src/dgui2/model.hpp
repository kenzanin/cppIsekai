#pragma once

// The library model is dgui's pure library header, shared verbatim so the two
// UIs cannot drift (spec dgui2-fltk-library-parity REQ-DGUI2-6). It needs only
// glaze + the STL: no imgui, no glfw, no FLTK.

#include "dgui/library_model.hpp"

namespace dgui2 {

using dgui::LibraryFilter;
using dgui::LibraryItem;
using dgui::LibrarySort;
using dgui::LibrarySummary;
using dgui::PluginCount;
using dgui::TriFilter;

/// \brief Web-parity filter predicate (plugin, text, tri-state badges).
[[nodiscard]] inline bool matches(const LibraryItem& it, const LibraryFilter& f) { return dgui::library_matches(it, f); }

/// \brief Sort predicate for the active key and direction.
[[nodiscard]] inline bool less(const LibraryItem& a, const LibraryItem& b, LibrarySort key, bool desc) {
    return dgui::library_less(a, b, key, desc);
}

/// \brief Sidebar counters folded from the saved rows.
[[nodiscard]] inline LibrarySummary summary(const std::vector<LibraryItem>& items) { return dgui::library_summary(items); }

/// \brief Read ratio of one title; -1 when the chapter total is unknown.
[[nodiscard]] inline double progress(const LibraryItem& it) noexcept { return dgui::library_progress(it); }

/// \brief Space one card row needs below its cover (title, meta, chips).
inline constexpr int kCardFooter = 96;

/// \brief Responsive grid dimensions from the available width (dgui's
///  compute_grid_metrics, without its ImGui style read).
struct GridMetrics {
    int cols = 1;
    int spacing = 8;
    int card_w = 176;
    int cover_w = 160;
    int cover_h = 227;
    int card_h = 335;
};

/// \brief Compute the column count and uniform card/cover sizes for \p avail_w.
[[nodiscard]] inline GridMetrics grid_metrics(int avail_w, int min_card_w = 176) {
    GridMetrics m;
    m.cols = std::max(1, (avail_w + m.spacing) / (min_card_w + m.spacing));
    m.card_w = std::max(140, (avail_w - m.spacing * (m.cols - 1)) / m.cols);
    m.cover_w = std::max(80, m.card_w - 16);
    m.cover_h = static_cast<int>(static_cast<float>(m.cover_w) * 1.42f);
    m.card_h = m.cover_h + kCardFooter;
    return m;
}

/// \brief Rows per page: one page is cols * 5 rows (Web grid parity).
[[nodiscard]] inline int rows_per_page(const GridMetrics& g) { return std::max(1, g.cols) * 5; }

} // namespace dgui2
