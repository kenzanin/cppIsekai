#pragma once

/** \file cache_internal.hpp
 *  \brief Internal helpers shared by the cache TUs (monolith split for
 *  compile parallelism). Not a public surface; cache.hpp stays the API.
 */

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "core/cache/chapter_key.hpp"
#include "core/cache/slug.hpp"

namespace cache::internal {

namespace fs = std::filesystem;

// Trailing dot-suffix of the key's path, sanitized; "bin" when absent.
inline std::string ext_of(const std::string& key) {
    // Query and fragment both sit outside the file name: a page url's
    // `#bytes=`/`#ref=` tail must not turn a .webp into "bin".
    const std::string path = key.substr(0, key.find_first_of("?#"));
    const auto slash = path.find_last_of('/');
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const auto dot = name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 == name.size() || name.size() - dot > 6) {
        {
            return "bin";
        }
    }
    std::string ext = name.substr(dot + 1);
    for (char& c : ext) {
        if (std::isalnum(static_cast<unsigned char>(c)) == 0) {
            return "bin";
        }
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext;
}

// v1 residue signature (D4): regular files sit directly in img/api/ and every
// one is sha-named; any subdir or foreign name is live v2 layout -- keep it.
inline bool legacy_v1(const fs::path& root) {
    bool seen = false;
    for (const char* kind : {"img"}) {
        std::error_code ec;
        fs::directory_iterator it(root / kind, ec);
        fs::directory_iterator end{};
        for (; !ec && it != end; it.increment(ec)) {
            std::error_code fec;
            if (it->is_directory(fec)) {
                {
                    return false;
                }
            }
            if (!it->is_regular_file(fec) || fec) {
                {
                    continue;
                }
            }
            const std::string name = it->path().filename().string();
            if (!name.empty() && name[0] == '.') {
                {
                    continue; // .tmp leftovers
                }
            }
            const std::string stem = it->path().stem().string();
            if (stem.size() != 40 || // 40 = sha1 hex
                !std::ranges::all_of(stem, [](unsigned char c) { return std::isxdigit(c); })) {
                {
                    return false;
                }
            }
            seen = true;
        }
    }
    return seen;
}

// V3 layout helpers: cover / chapter dir / hash fallback rel_path builders.
// Cover ratio rides in the filename as fixed-point 4 digits (no dot):
// <hash>-6988.webp == ratio 0.6988. Sidecar .json files are gone.
inline std::string cover_rel(const std::string& plugin, const std::string& url_hash, const std::string& ext,
                             double ratio) {
    const int r4 = ratio > 0.0 ? static_cast<int>(std::lround(ratio * 10000.0)) : 0;
    return plugin + "/cover/" + url_hash + "-" + std::to_string(r4) + "." + ext;
}

/** \brief Ratio from a cover filename tail "<hash>-<r4>.<ext>"; 0.0 when
 *  absent/zero (old files without the suffix keep serving, no header). */
inline double ratio_from_name(const std::string& name) {
    const auto dot = name.find_last_of('.');
    if (dot == std::string::npos) {
        {
            return 0.0;
        }
    }
    const auto dash = name.find_last_of('-', dot);
    if (dash == std::string::npos) {
        {
            return 0.0;
        }
    }
    const std::string digits = name.substr(dash + 1, dot - dash - 1);
    if (digits.empty() || digits.size() > 5 || !std::ranges::all_of(digits, ::isdigit)) {
        {
            return 0.0;
        }
    }
    return static_cast<double>(std::stoi(digits)) / 10000.0;
}

inline std::string page_rel(const std::string& plugin, const std::string& slug, int chapter, int page,
                            const std::string& chapter_id = {}) {
    // pad(n) = min-3 zero-padding: ch 2 -> ch002, ch 12 -> ch012, ch 123 -> ch123
    const auto pad = [](int n) {
        auto s = std::to_string(n);
        while (s.size() < 3) {
            s.insert(s.begin(), '0');
        }
        return s;
    };
    // One chapter dir per chapter id; the suffix is fs-safe (path separators
    // in the last 8 chars become '_') so slash-bearing ids stay flat.
    // Duplicate chapter numbers (multi-language releases share ch N) collide
    // on number-only dirs, so the id8 suffix separates them; empty id keeps
    // the legacy plain chNNN.
    std::string dir = "ch" + pad(chapter);
    if (!chapter_id.empty()) {
        const std::string suffix = chapter_id_suffix(chapter_id);
        if (!suffix.empty()) {
            dir += '-';
            dir += suffix;
        }
    }
    return plugin + "/manga/" + slug_dir(slug) + "/" + dir + "/p" + pad(page);
}

} // namespace cache::internal
