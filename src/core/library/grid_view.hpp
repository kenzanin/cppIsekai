#pragma once

#include "core/library/grid_query.hpp"
#include "core/store/store.hpp"

#include <glaze/glaze.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace core::library {

/** \brief One page of saved rows, plus the counts the grid toolbar/pager need. */
struct GridPage {
    std::vector<const SavedManga*> items;
    int total{0};
    int page{1};
    int per_page{30};
    int pages{1};
};

/** \brief Full-shelf aggregates (one pass over saved_list): sidebar counts, stat
 *  cards, chip visibility and the plugin rail counts. */
struct ShelfStats {
    int total{0};
    int dup_total{0};
    int pinned_total{0};
    int stat_read{0};
    int stat_done{0};
    int stat_new{0};
    int stat_ongoing{0};
    int stat_complete{0};
    int stat_unknown{0};
    bool has_dup{false};
    bool has_stats{false};
    bool has_orphan{false};
    std::map<std::string, int> saved_by_plugin;
};

inline std::string lower_ascii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

inline std::string alt_titles_text(const std::string& raw) {
    if (raw.empty()) {
        return {};
    }
    glz::generic arr;
    if (glz::read_json(arr, raw) != glz::error_code::none || !arr.is_array()) {
        return raw;
    }
    std::string out;
    for (const auto& el : arr.get_array()) {
        if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr && !s->empty()) {
            if (!out.empty()) {
                out += ' ';
            }
            out += *s;
        }
    }
    return out;
}

/** \brief Case-insensitive haystack used by `q`: name + alt titles + display synopsis. */
inline std::string haystack(const SavedManga& m) {
    return lower_ascii(m.name + ' ' + alt_titles_text(m.alt_titles) + ' ' +
                       (m.synopsis_display.empty() ? m.synopsis : m.synopsis_display));
}

inline bool grid_matches(const SavedManga& m, const GridQuery& q, bool orphan) {
    if (q.pin_only && m.pinned == 0) {
        return false;
    }
    if (!q.plugin.empty() && m.plugin != q.plugin) {
        return false;
    }
    if (!q.q.empty() && haystack(m).find(lower_ascii(q.q)) == std::string::npos) {
        return false;
    }
    if (q.dup && m.dup_group == 0) {
        return false;
    }
    const auto flag = [&](int bit) { return (m.status_flags & bit) != 0; };
    const auto state = [&](const char* k) -> std::string {
        const auto it = q.filter_state.find(k);
        return it == q.filter_state.end() ? std::string{} : it->second;
    };
    const auto chip = [&](const char* k, bool yes) {
        const std::string st = state(k);
        if (st == "show" && !yes) {
            return false;
        }
        if (st == "hide" && yes) {
            return false;
        }
        return true;
    };
    return chip("new", flag(1)) && chip("done", flag(2)) && chip("ongoing", flag(4)) &&
           chip("hiatus", flag(8)) && chip("canceled", flag(16)) && chip("completed", flag(32)) &&
           chip("orphan", orphan);
}

/** \brief Stable comparator matching the retired client cmpFn with deterministic tiebreaks. */
inline bool grid_less(const SavedManga& a, const SavedManga& b, const GridQuery& q) {
    const double d = q.effective_dir() == "desc" ? -1.0 : 1.0;
    const double lname = [&] {
        const auto la = lower_ascii(a.name);
        const auto lb = lower_ascii(b.name);
        if (la != lb) {
            return la < lb ? -1.0 : 1.0;
        }
        return 0.0;
    }();
    const auto ratio = [](const SavedManga& m) {
        return m.total_ch > 0 ? static_cast<double>(m.read_ch) / static_cast<double>(m.total_ch) : 0.0;
    };
    double cmp = 0.0;
    if (q.sort == "added") {
        cmp = d * (static_cast<double>(a.added_at) - static_cast<double>(b.added_at));
    } else if (q.sort == "title") {
        cmp = d * lname;
    } else if (q.sort == "progress") {
        cmp = d * (ratio(a) - ratio(b));
    } else if (q.sort == "read") {
        cmp = d * (static_cast<double>(a.last_read_at) - static_cast<double>(b.last_read_at));
    } else if (q.sort == "update") {
        cmp = d * (static_cast<double>(a.updated_at) - static_cast<double>(b.updated_at));
    } else if (q.sort == "dup") {
        // Non-zero dup groups first (contiguous clusters), then group id, then name.
        const bool ad = a.dup_group > 0;
        const bool bd = b.dup_group > 0;
        if (ad != bd) {
            return ad;
        }
        cmp = d * (static_cast<double>(a.dup_group) - static_cast<double>(b.dup_group));
        if (cmp == 0.0) {
            cmp = lname;
        }
    }
    if (cmp != 0.0) {
        return cmp < 0.0;
    }
    if (a.added_at != b.added_at) {
        return a.added_at > b.added_at;
    }
    if (lname != 0.0) {
        return lname < 0.0;
    }
    if (a.plugin != b.plugin) {
        return a.plugin < b.plugin;
    }
    return a.slug < b.slug;
}

/** \brief Filter, sort and slice one full `saved_list()` read.
 *  `registered` holds registered plugin ids; a row whose plugin is absent is orphan. */
inline GridPage filter_sort_page(const std::vector<SavedManga>& saved, const GridQuery& query,
                                 const std::unordered_set<std::string>& registered) {
    std::vector<const SavedManga*> vis;
    vis.reserve(saved.size());
    for (const auto& m : saved) {
        const bool orphan = registered.find(m.plugin) == registered.end();
        if (grid_matches(m, query, orphan)) {
            vis.push_back(&m);
        }
    }
    std::sort(vis.begin(), vis.end(), [&](const SavedManga* a, const SavedManga* b) {
        return grid_less(*a, *b, query);
    });
    GridPage out;
    out.total = static_cast<int>(vis.size());
    out.per_page = query.per_page;
    out.pages = std::max(1, (out.total + out.per_page - 1) / out.per_page);
    out.page = std::clamp(query.page, 1, out.pages);
    const auto start = static_cast<std::size_t>((out.page - 1) * out.per_page);
    const auto end = std::min(vis.size(), start + static_cast<std::size_t>(out.per_page));
    out.items.assign(vis.begin() + static_cast<std::ptrdiff_t>(start),
                     vis.begin() + static_cast<std::ptrdiff_t>(end));
    return out;
}

inline ShelfStats shelf_stats(const std::vector<SavedManga>& saved,
                              const std::unordered_set<std::string>& registered) {
    ShelfStats s;
    s.total = static_cast<int>(saved.size());
    for (const auto& m : saved) {
        ++s.saved_by_plugin[m.plugin];
        if (m.dup_group > 0) {
            ++s.dup_total;
        }
        if (m.pinned != 0) {
            ++s.pinned_total;
        }
        if (m.read_ch > 0) {
            ++s.stat_read;
        }
        if ((m.status_flags & 2) != 0) {
            ++s.stat_done;
        }
        if ((m.status_flags & 1) != 0) {
            ++s.stat_new;
        }
        if ((m.status_flags & 4) != 0) {
            ++s.stat_ongoing;
        } else if ((m.status_flags & 32) != 0) {
            ++s.stat_complete;
        } else if ((m.status_flags & (8 | 16 | 128)) == 0) {
            ++s.stat_unknown;
        }
        if (m.total_ch > 0) {
            s.has_stats = true;
        }
        if (registered.find(m.plugin) == registered.end()) {
            s.has_orphan = true;
        }
    }
    s.has_dup = s.dup_total > 0;
    return s;
}

} // namespace core::library
