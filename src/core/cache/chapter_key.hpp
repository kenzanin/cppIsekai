#pragma once

/** \file chapter_key.hpp
 *  \brief Filesystem-safe chapter-id suffix shared by cache paths, state
 *  counters and CBZ export keys. Pure string work (no hash-library deps). */

#include <string>
#include <string_view>

namespace cache {

/** \brief Filesystem-safe trailing component for a chapter cache dir.
 *  Last 8 characters of the id; trailing path separators are dropped (the fs
 *  used to collapse them) and remaining / or \\ become '_' so ids like
 *  ".../v02/c013.3" stay one flat directory name instead of nesting. */
inline std::string chapter_id_suffix(std::string_view id) {
    std::string s{id.size() <= 8 ? id : id.substr(id.size() - 8)};
    while (!s.empty() && (s.back() == '/' || s.back() == '\\')) {
        s.pop_back();
    }
    for (char& c : s) {
        if (c == '/' || c == '\\') {
            c = '_';
        }
    }
    return s;
}

} // namespace cache
