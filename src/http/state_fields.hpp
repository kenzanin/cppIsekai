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
 * \brief The cache-dir name page_rel's id8 suffix produces for a chapter id.
 *
 *  page_rel appends id[-8:] verbatim; for ids ending in '/' (mangacatalog's
 *  "...chapter-1/") the built dir is "ch016-apter-1/" and the extra slash
 *  collapses into the path separator when the page file lands, so the on-disk
 *  name is "ch016-apter-1" -- 7 visible chars, the slash eaten. Emulate that
 *  here: take the last 8, then drop a trailing '/' (an id without one, like
 *  1manga's "...:chapter-1" -> "hapter-1", is unchanged).
 */
[[nodiscard]] inline std::string chapter_dir_suffix(const std::string& id) {
    const std::string s8 = id.size() <= 8 ? id : id.substr(id.size() - 8);
    return (!s8.empty() && s8.back() == '/') ? s8.substr(0, s8.size() - 1) : s8;
}

} // namespace http::api
