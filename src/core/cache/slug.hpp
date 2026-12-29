#pragma once

/** \file slug.hpp
 *  \brief slug -- manga title -> filesystem-safe lowercase folder name
 *  (design D1).
 *
 *  Pure/header-only: no crow, no cache.hpp, no DB. Collision rule per spec
 *  "Slug uniqueness without a DB": suffix `-<last 8 chars of id>` only when a
 *  second id lands on the same base slug; a lone manga is never suffixed. */

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

#include "core/cache/sha1.hpp"

namespace cache {

inline constexpr std::size_t slug_max = 64;

/** Directory component width: 40 slug chars + '-' + 8 hash hex. */
inline constexpr std::size_t slug_dir_max = 40;

/** \brief Longest prefix <= max that ends on a UTF-8 character boundary. */
inline std::size_t capped_len(std::string_view s, std::size_t max) {
    std::size_t n = std::min(s.size(), max);
    while (n > 0 && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0U) == 0x80U) {
        --n;
    }
    return n;
}

/** \brief Base slug: [a-z0-9] plus verbatim non-ASCII UTF-8 (keeps CJK
 *  titles unique; bytes >= 0x80 are fs-safe), runs of anything else collapsed
 *  to one '-', trimmed. Empty/blank title -> "untitled". */
inline std::string slug_base(std::string_view title) {
    std::string s;
    s.reserve(title.size());
    bool sep = true; // swallows leading separators
    for (char ch : title) {
        const auto c = static_cast<unsigned char>(ch);
        if (c >= 0x80) {
            s.push_back(ch);
            sep = false;
        } else if (std::isalnum(c) != 0) {
            s.push_back(static_cast<char>(std::tolower(c)));
            sep = false;
        } else if (!sep) {
            s.push_back('-');
            sep = true;
        }
    }
    while (!s.empty() && s.back() == '-') {
        s.pop_back();
    }
    s.resize(capped_len(s, slug_max));
    return s.empty() ? std::string("untitled") : s;
}

/** \brief On-disk directory component for a manga slug, uniform for every
 *  length: "<first 40 chars>-<sha1-8>". A slug doubles as a cache directory
 *  name and real ones reach 202 chars; the hash suffix also separates titles
 *  sharing a long common prefix. Pure: slug in, name out, no DB. */
inline std::string slug_dir(std::string_view slug) {
    std::string dir{slug.substr(0, capped_len(slug, slug_dir_max))};
    dir += '-';
    dir += sha1_hex(std::string(slug)).substr(0, 8);
    return dir;
}

/** \brief Cache namespace for a plugin: the slugified display name, falling
 *  back to the plugin id when the name is blank or slugifies to nothing.
 *
 *  Cache paths key on THIS, not on the plugin id, so a plugin's cache survives
 *  changing its id or folder name -- what has to stay stable is the display
 *  name. Two plugins sharing a display name share a cache directory. */
inline std::string cache_ns(std::string_view plugin_id, std::string_view name) {
    if (name.find_first_not_of(" \t\r\n") == std::string_view::npos) {
        return std::string(plugin_id);
    }
    std::string s = slug_base(name);
    return s == "untitled" ? std::string(plugin_id) : s;
}

} // namespace cache
