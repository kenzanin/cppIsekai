#pragma once

// Pure library model + JSON/URL helpers: no ImGui, no GLFW, no FLTK. Both
// desktop shells (src/dgui on ImGui, src/dgui2 on FLTK) include this header, so
// their filter/sort/paging behaviour cannot drift apart.

#include <glaze/glaze.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dgui {

/**
 * \brief Percent-encode a string for use in URL query parameters.
 */
[[nodiscard]] inline std::string url_encode(std::string_view input) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() * 3 / 2 + 4);
    for (const unsigned char c : input) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4U) & 0x0FU]);
            out.push_back(kHex[c & 0x0FU]);
        }
    }
    return out;
}

/**
 * \brief Build the daemon /cache/img request path for a cover URL.
 */
[[nodiscard]] inline std::string cover_cache_path(std::string_view cover_url, std::string_view plugin,
                                                  std::string_view slug = {}) {
    if (cover_url.empty()) {
        return {};
    }
    if (cover_url.starts_with("/cache/img")) {
        return std::string(cover_url);
    }
    std::string path = "/cache/img?url=" + url_encode(cover_url) + "&cover=1&plugin=" + url_encode(plugin);
    if (!slug.empty()) {
        path += "&slug=" + url_encode(slug);
    }
    return path;
}

/**
 * \brief Return true if haystack contains needle using ASCII case-insensitive matching.
 */
[[nodiscard]] inline bool contains_icase(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
                          [](char a, char b) {
                              return std::tolower(static_cast<unsigned char>(a)) ==
                                     std::tolower(static_cast<unsigned char>(b));
                          });
    return it != haystack.end();
}

/**
 * \brief Extract a string field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline std::string json_str(const glz::generic::object_t& obj, const char* key,
                                          std::string fallback = {}) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* s = std::get_if<std::string>(&it->second.data); s != nullptr) {
        return *s;
    }
    return fallback;
}

/**
 * \brief Extract an integer field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline int json_int(const glz::generic::object_t& obj, const char* key, int fallback = 0) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* n = std::get_if<double>(&it->second.data); n != nullptr) {
        return static_cast<int>(*n);
    }
    return fallback;
}

/**
 * \brief Extract a floating-point field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline double json_double(const glz::generic::object_t& obj, const char* key, double fallback = 0.0) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* n = std::get_if<double>(&it->second.data); n != nullptr) {
        return *n;
    }
    return fallback;
}

/**
 * \brief Extract a boolean field from a glaze generic JSON object, or return fallback.
 */
[[nodiscard]] inline bool json_bool(const glz::generic::object_t& obj, const char* key, bool fallback = false) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return fallback;
    }
    if (const auto* b = std::get_if<bool>(&it->second.data); b != nullptr) {
        return *b;
    }
    // crow's json serializes some bool columns as 0/1 (e.g. /api/library pinned),
    // so a numeric flag is the same boolean, not a type error.
    if (const auto* n = std::get_if<double>(&it->second.data); n != nullptr) {
        return *n != 0.0;
    }
    return fallback;
}

/**
 * \brief Byte offset of the UTF-8 codepoint boundary after n codepoints (never splits a char).
 */
[[nodiscard]] inline std::size_t utf8_prefix_bytes(std::string_view s, std::size_t n) {
    std::size_t i = 0;
    while (i < s.size() && n > 0) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
        i += len;
        --n;
    }
    return std::min(i, s.size());
}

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
 * \brief Library ordering: the active key with the chosen direction and a
 *  newest-added tie-break. Pin state is not part of the order -- pins live on
 *  the Pinned page, so the Library grid stays natural and just marks them.
 */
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
    std::vector<PluginCount> plugins; // one row per plugin, most titles first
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
    // Biggest library first, name as tie-break so equal counts keep a stable order.
    std::sort(s.plugins.begin(), s.plugins.end(), [](const PluginCount& a, const PluginCount& b) {
        return a.titles != b.titles ? a.titles > b.titles : a.plugin < b.plugin;
    });
    return s;
}

} // namespace dgui
