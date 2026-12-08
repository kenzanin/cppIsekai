#pragma once

#include "app_state.hpp"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace dgui {

/**
 * \brief One saved manga entry returned by GET /api/library.
 */
struct LibraryItem {
    std::string plugin;
    std::string slug;
    std::string name;
    std::string cover;
    std::string cover_path;
    std::string status;
    std::string state;
    int total_ch = 0;
    int read_ch = 0;
    int status_flags = 0;
    int dup_group = 0;
    std::int64_t added_at = 0;
    std::int64_t last_read_at = 0;
    std::int64_t updated_at = 0;
    bool pinned = false;

    /**
     * \brief Return true if this manga is marked done via status_flags or chapter progress.
     */
    [[nodiscard]] bool is_done() const noexcept {
        return (status_flags & 2) != 0 || (total_ch > 0 && read_ch >= total_ch);
    }

    /**
     * \brief Return true if this manga has an unread update flag.
     */
    [[nodiscard]] bool is_new() const noexcept { return (status_flags & 1) != 0; }
};

/**
 * \brief Sort keys shared with the Web grid toolbar (library-grid-controls).
 */
enum class LibrarySort { Added, Title, Progress, Read, Update, Dup };

/**
 * \brief Web badge filters cycle off -> show -> hide -> off.
 */
enum class TriFilter { Off, Show, Hide };

/**
 * \brief One grid toolbar state: the controls the Web grid exposes. The Web
 *  keeps them in localStorage; DGUI keeps them in memory per session.
 */
struct LibraryFilter {
    char query[256] = {};
    std::string plugin; // '' = every plugin
    LibrarySort sort = LibrarySort::Read;
    bool desc = true; // direction of the active key (Web default: recent read desc)
    TriFilter is_new = TriFilter::Off;
    TriFilter done = TriFilter::Off;
    TriFilter ongoing = TriFilter::Off;
    TriFilter hiatus = TriFilter::Off;
    TriFilter canceled = TriFilter::Off;
    TriFilter completed = TriFilter::Off;
    TriFilter dup = TriFilter::Off;
};

/**
 * \brief Read ratio of one title; -1 when the chapter total is unknown (Web parity).
 */
[[nodiscard]] inline double library_progress(const LibraryItem& it) noexcept {
    return it.total_ch > 0 ? static_cast<double>(it.read_ch) / static_cast<double>(it.total_ch) : -1.0;
}

/**
 * \brief Web-parity filter predicate: plugin, text, and the 3-state badge filters.
 */
[[nodiscard]] inline bool library_matches(const LibraryItem& it, const LibraryFilter& f) {
    if (!f.plugin.empty() && it.plugin != f.plugin) {
        return false;
    }
    if (!contains_icase(it.name, f.query) && !contains_icase(it.plugin, f.query)) {
        return false;
    }
    const auto pass = [](TriFilter t, bool has) {
        return t == TriFilter::Off || (t == TriFilter::Show ? has : !has);
    };
    const int flags = it.status_flags;
    return pass(f.is_new, (flags & 1) != 0) && pass(f.done, it.is_done()) && pass(f.ongoing, (flags & 4) != 0) &&
           pass(f.hiatus, (flags & 8) != 0) && pass(f.canceled, (flags & 16) != 0) &&
           pass(f.completed, (flags & 32) != 0) && pass(f.dup, it.dup_group > 0);
}

/**
 * \brief Sort value of one title for the given key (Dup puts uniques last).
 */
[[nodiscard]] inline double library_sort_value(const LibraryItem& it, LibrarySort key) noexcept {
    switch (key) {
    case LibrarySort::Added:
        return static_cast<double>(it.added_at);
    case LibrarySort::Progress:
        return library_progress(it);
    case LibrarySort::Read:
        return static_cast<double>(it.last_read_at);
    case LibrarySort::Update:
        return static_cast<double>(it.updated_at);
    case LibrarySort::Dup:
        return it.dup_group > 0 ? static_cast<double>(it.dup_group) : -1.0;
    case LibrarySort::Title:
        break;
    }
    return 0.0;
}

/**
 * \brief Row-set predicate: Library keeps every match, Pinned keeps pinned only.
 */
[[nodiscard]] inline bool library_on_page(const LibraryItem& it, bool pinned_page) noexcept {
    return !pinned_page || it.pinned;
}

/**
 * \brief Web-parity ordering: pinned rows first, then the active key with the
 *  chosen direction and newest-added tie-break. Keeping pinned above the sort
 *  key (not inside it) is what lets a mixed duplicate cluster read as one group
 *  on a single page instead of splitting across Library and Pinned.
 */
[[nodiscard]] inline bool library_ordered(const LibraryItem& a, const LibraryItem& b, LibrarySort key, bool desc);

[[nodiscard]] inline bool library_less(const LibraryItem& a, const LibraryItem& b, LibrarySort key, bool desc) {
    if (key == LibrarySort::Title) {
        const int c = a.name.compare(b.name);
        if (c != 0) {
            return desc ? c > 0 : c < 0;
        }
    } else {
        const double va = library_sort_value(a, key);
        const double vb = library_sort_value(b, key);
        if (va != vb) {
            return desc ? va > vb : va < vb;
        }
    }
    return a.added_at > b.added_at; // equal keys: newest added first (Web tie-break)
}

inline bool library_ordered(const LibraryItem& a, const LibraryItem& b, LibrarySort key, bool desc) {
    if (a.pinned != b.pinned) {
        return a.pinned;
    }
    return library_less(a, b, key, desc);
}

/**
 * \brief Number of pages for a page size (always at least one).
 */
[[nodiscard]] inline int library_page_count(int total, int per_page) noexcept {
    if (per_page <= 0) {
        return 1;
    }
    return std::max(1, (total + per_page - 1) / per_page);
}

/**
 * \brief One sidebar navigator row: a plugin present in the saved library and
 *  how many titles it owns.
 */
struct PluginCount {
    std::string plugin;
    int titles = 0;
};

/**
 * \brief Sidebar counters of the saved library (Web home.mustache summary).
 */
struct LibrarySummary {
    int total = 0;
    int pinned = 0;
    int duplicates = 0; // titles carrying a duplicate cluster id
    int done = 0;
    int unread = 0;                  // read_ch == 0
    std::vector<PluginCount> plugins; // first-seen order, one row per plugin
};

/**
 * \brief Fold GET /api/library rows into the sidebar counters.
 */
[[nodiscard]] inline LibrarySummary library_summary(const std::vector<LibraryItem>& items) {
    LibrarySummary s;
    s.total = static_cast<int>(items.size());
    for (const auto& it : items) {
        s.pinned += it.pinned ? 1 : 0;
        s.duplicates += it.dup_group > 0 ? 1 : 0;
        s.done += it.is_done() ? 1 : 0;
        s.unread += it.read_ch == 0 ? 1 : 0;
        const auto row = std::find_if(s.plugins.begin(), s.plugins.end(),
                                      [&](const PluginCount& p) { return p.plugin == it.plugin; });
        if (row == s.plugins.end()) {
            s.plugins.push_back({it.plugin, 1});
        } else {
            ++row->titles;
        }
    }
    return s;
}

/**
 * \brief Library grid view backed by GET /api/library: one paged grid whose row
 *  set follows the active page (Pinned vs Library), Web-parity filter/sort
 *  toolbar, and the sidebar summary the desktop sidebar renders.
 */
class LibraryView {
public:
    /**
     * \brief Schedule an asynchronous refresh from GET /api/library.
     */
    void refresh(const HttpClient& client);

    /**
     * \brief Render the toolbar and the paged grid for the active page.
     */
    void render(AppState& state);

    /**
     * \brief Sidebar snapshot of the last payload (zeroed before the first load).
     */
    [[nodiscard]] LibrarySummary summary() const;

    /**
     * \brief Active plugin filter ('' = every plugin).
     */
    [[nodiscard]] std::string plugin_filter() const { return filter_.plugin; }

    /**
     * \brief Sidebar handoffs, UI thread only: filter to one plugin, toggle the
     *  duplicate filter, or reset every control.
     */
    void filter_plugin(std::string plugin);
    void toggle_duplicates();
    void reset_filters();

private:
    void render_card(AppState& state, const LibraryItem& item, const GridMetrics& grid);

    BackgroundWorker worker_;
    mutable std::mutex mutex_;
    bool initialized_ = false;
    bool loading_ = false;
    bool has_online_update_ = false;
    bool last_online_ = false;
    std::string error_;
    std::vector<LibraryItem> items_;
    LibraryFilter filter_;
    int page_ = 1;
};

} // namespace dgui
