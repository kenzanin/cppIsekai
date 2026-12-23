#pragma once

/** \file state_fields.hpp
 *  \brief Which per-chapter counters `/chapter/state` reports, and when.
 *
 *  `cached` and `total` answer different questions and are learned by different
 *  halves of the host:
 *
 *  - `cached` is a disk fact: the number of page files in the chapter's cache
 *    directory, a filesystem walk the route already does.
 *  - `total` is a store fact: the site's page count, known only after a parse
 *    persisted `chapter_pages` rows -- which happens when a chapter is opened.
 *
 *  Gating `cached` behind `total` (the old shape) hid exactly the case the
 *  prefetch worker creates: reading the last page of chapter N spills the
 *  window into N+1 and writes its images, but N+1 was never opened, so it has
 *  no rows and reported nothing. The detail row then showed `-` for a chapter
 *  that was already half on disk.
 */

#include <optional>

namespace http::api {

/** \brief The two counter fields one chapter row may carry. Absent = omit. */
struct ChapterCacheFields {
    std::optional<int> total;
    std::optional<int> cached;
};

/**
 * \brief Resolve the counters to report for one chapter.
 *
 *  \param total           stored page count (0 when the page list was never parsed)
 *  \param cached_on_disk  files found in the chapter's cache dir (nullopt = no dir)
 *
 *  A known total always reports both fields, so a cleared chapter reads
 *  `cached: 0` rather than an absent `-`. An unknown total still reports a
 *  non-zero disk count -- that is the prefetched-but-never-opened chapter.
 */
[[nodiscard]] inline ChapterCacheFields chapter_cache_fields(int total, std::optional<int> cached_on_disk) {
    ChapterCacheFields fields;
    if (total > 0) {
        fields.total = total;
        fields.cached = cached_on_disk.value_or(0);
    } else if (cached_on_disk && *cached_on_disk > 0) {
        fields.cached = cached_on_disk;
    }
    return fields;
}

/**
 * \brief Build the expected cache directory name for a chapter id.
 *
 * page_rel builds directories as chNNN-<id8> where NNN is the zero-padded
 * chapter number and id8 is the last 8 chars of the chapter id (with trailing
 * slash stripped, since the fs ate it as a path separator). This function
 * reconstructs that exact name so cached_for can match one chapter directory
 * precisely instead of suffix-matching (which collides when every chapter id
 * ends with the same suffix, e.g. all "...chapter-N-eng-li").
 *
 * \param id  chapter id like "makutsu-no-ou-yomei-ikkagetsu-chapter-1-eng-li"
 * \return expected cache directory name like "ch001-eng-li", or last-8-chars
 *         fallback when the chapter number cannot be parsed.
 */
[[nodiscard]] inline std::string chapter_dir_name(const std::string& id) {
    size_t chap_pos = id.find("-chapter-");
    if (chap_pos != std::string::npos) {
        size_t num_start = chap_pos + 9; // after "-chapter-"
        size_t num_end = id.find('-', num_start);
        if (num_end != std::string::npos) {
            std::string chap_num = id.substr(num_start, num_end - num_start);
            if (!chap_num.empty() &&
                chap_num.find_first_not_of("0123456789") == std::string::npos &&
                chap_num.size() <= 3) {
                std::string dir = "ch" + std::string(3 - chap_num.size(), '0') + chap_num + "-";
                const std::string s8 = id.size() <= 8 ? id : id.substr(id.size() - 8);
                // strip trailing '/' (fs collapses it as path separator)
                std::string id8 = (!s8.empty() && s8.back() == '/') ? s8.substr(0, s8.size() - 1) : s8;
                dir += id8;
                return dir;
            }
        }
    }
    // Fallback: last 8 chars (original behaviour, may collide)
    const std::string s8 = id.size() <= 8 ? id : id.substr(id.size() - 8);
    return (!s8.empty() && s8.back() == '/') ? s8.substr(0, s8.size() - 1) : s8;
}

/** \brief The cache-dir suffix extracted from a chapter id.
 *  Kept for callers that only need the trailing portion; chapter_dir_name is
 *  preferred for precise directory matching.
 */
[[nodiscard]] inline std::string chapter_dir_suffix(const std::string& id) {
    const std::string s8 = id.size() <= 8 ? id : id.substr(id.size() - 8);
    return (!s8.empty() && s8.back() == '/') ? s8.substr(0, s8.size() - 1) : s8;
}

} // namespace http::api
