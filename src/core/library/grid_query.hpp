#pragma once

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>

namespace core::library {

/** \brief Server-authoritative query state of the Library grid.
 *  Flat string fields so core never depends on an HTTP framework. */
struct GridQuery {
    std::string q;
    std::string plugin;
    std::string sort{"read"};
    std::string dir; // 'asc' | 'desc'; empty = default for the sort key
    bool dup{false};
    bool pin_only{false};
    std::map<std::string, std::string> filter_state;
    int page{1};
    int per_page{30};

    /** \brief Effective direction: 'read' defaults to desc, all other keys ascending. */
    std::string effective_dir() const {
        if (dir == "asc" || dir == "desc") {
            return dir;
        }
        return sort == "read" ? "desc" : "asc";
    }
};

inline constexpr int kMaxPerPage = 60;

/** \brief Parse a flat key/value parameter map (Crow url_params flattened by the
 *  HTTP adapter) into a clamped GridQuery. Unknown sort keys fall back to 'read'.
 *  `dup=1` re-engages cluster order and `sort=dup` implies the dup chip. */
inline GridQuery parse_grid_query(const std::map<std::string, std::string>& p) {
    GridQuery q;
    const auto get = [&](const char* key) -> std::string {
        const auto it = p.find(key);
        return it == p.end() ? std::string{} : it->second;
    };
    q.q = get("q");
    q.plugin = get("plugin");
    const std::string s = get("sort");
    if (s == "added" || s == "title" || s == "progress" || s == "read" || s == "update" || s == "dup") {
        q.sort = s;
    }
    q.dir = get("dir");
    q.dup = get("dup") == "1";
    q.pin_only = get("pin") == "1";
    if (q.dup && q.sort == "read") {
        q.sort = "dup";
    }
    if (q.sort == "dup") {
        q.dup = true;
    }
    const std::string f = get("f");
    if (!f.empty()) {
        std::size_t start = 0;
        while (start <= f.size()) {
            const auto comma = f.find(',', start);
            const std::string kv = f.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
            const auto colon = kv.find(':');
            if (colon != std::string::npos) {
                const std::string k = kv.substr(0, colon);
                const std::string v = kv.substr(colon + 1);
                if ((v == "show" || v == "hide" || v == "off") &&
                    (k == "new" || k == "done" || k == "ongoing" || k == "hiatus" || k == "canceled" ||
                     k == "completed" || k == "orphan")) {
                    q.filter_state[k] = v;
                }
            }
            if (comma == std::string::npos) {
                break;
            }
            start = comma + 1;
        }
    }
    if (const int n = std::atoi(get("page").c_str()); n > 0) {
        q.page = n;
    }
    if (const int n = std::atoi(get("perPage").c_str()); n > 0) {
        q.per_page = std::clamp(n, 1, kMaxPerPage);
    }
    return q;
}

} // namespace core::library
