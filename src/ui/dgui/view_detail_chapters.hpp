#pragma once

#include "view_detail_data.hpp"

#include "core/cache/chapter_key.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace dgui {

/**
 * \brief Detail reload trigger. A changed selection always loads; otherwise a
 * pending reader position save needs exactly one reload, so the header
 * (Continue Read + per-chapter read/cached counters) matches what the reader
 * just wrote. Regression lock: the flag used to have no consumer, which left
 * Continue Read pointing at the chapter the user had already left.
 */
[[nodiscard]] inline bool detail_needs_reload(bool selection_changed, bool position_dirty, bool has_selection) {
    return has_selection && (selection_changed || position_dirty);
}

/**
 * \brief True when a finished migration outcome still belongs to the pending
 *        source. The user can cancel and start another migration while the POST
 *        is in flight, so a stale outcome must not clear the new pending source.
 */
[[nodiscard]] inline bool migration_result_matches(const std::string& pending_plugin, const std::string& pending_id,
                                                   const std::string& posted_plugin, const std::string& posted_id) {
    return !posted_id.empty() && pending_plugin == posted_plugin && pending_id == posted_id;
}

/**
 * \brief Cache/export directory name for a chapter (ch003-<id8>).
 *        Mirrors page_rel: integer chapter prefix plus the sanitized chapter-id
 *        suffix, so fractional chapters address their exact cache directory.
 */
[[nodiscard]] inline std::string chapter_dir_slug(double number, const std::string& chapter_id = {}) {
    if (!(number >= 0.0) || number > 9999.0) {
        return "chx";
    }
    const auto whole = static_cast<long long>(number);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "ch%03lld", whole);
    std::string out(buf);
    const std::string suffix = cache::chapter_id_suffix(chapter_id);
    if (!suffix.empty()) {
        out += "-" + suffix;
    }
    return out;
}

/**
 * \brief True when every page of the chapter is on disk (same gate as the Web CBZ button).
 */
[[nodiscard]] inline bool chapter_cbz_ready(const ChapterItem& ch) {
    return ch.total_pages > 0 && ch.cached_pages >= ch.total_pages;
}

/**
 * \brief Merge one /chapter/state entry into a chapter row.
 *
 *  A row with a toggle in flight keeps its optimistic flags: a poll that lands
 *  between the click and the POST reply must not undo it. Counters always
 *  merge -- they are a disk fact the user asked to watch.
 */
inline void merge_chapter_state(ChapterItem& ch, bool skipped, bool read, int read_pages, int total_pages,
                                int cached_pages) {
    if (!ch.action_pending) {
        ch.is_skipped = skipped;
        ch.is_read = read;
        ch.read_pages = read_pages;
    }
    ch.total_pages = total_pages;
    ch.cached_pages = cached_pages;
}

/**
 * \brief True when the counters poll may start this frame (REQ-DGUI-36).
 *
 *  Armed by a reader position save, and only while the load has settled: the
 *  ids a poll asks about must be the ones on screen. Detail is the only caller,
 *  so "Detail is not the active view" needs no check here.
 */
[[nodiscard]] inline bool counters_poll_due(bool armed, bool in_flight, bool loading, bool has_chapters,
                                            std::chrono::steady_clock::duration since_last) {
    return armed && !in_flight && !loading && has_chapters && since_last >= std::chrono::seconds(2);
}

/** \brief How long the counters poll keeps asking after the last movement.
 *
 *  The prefetch worker walks its window sequentially, so a quiet sample proves
 *  nothing: the reload's own /chapter/state lands before the worker writes
 *  anything, and a slow site can stay quiet for tens of seconds between files.
 *  The poll therefore disarms on elapsed time since the counters last moved,
 *  not on the first quiet sample (REQ-DGUI-36). */
inline constexpr std::chrono::seconds kCountersGrace{30};

/** \brief True once the counters have sat still for the whole grace window. */
[[nodiscard]] inline bool counters_settled(std::chrono::steady_clock::time_point last_move,
                                           std::chrono::steady_clock::time_point now) {
    return now - last_move >= kCountersGrace;
}

/** \brief Sum of the cached counters, the "did anything move?" signal for the poll. */
[[nodiscard]] inline int total_cached_pages(const std::vector<ChapterItem>& chapters) {
    int sum = 0;
    for (const auto& ch : chapters) {
        sum += ch.cached_pages;
    }
    return sum;
}

/**
 * \brief Lowest-numbered chapter, i.e. where a fresh title starts (Web `startOrContinue`).
 *
 * Picks by number, not by row: the payload order is not a contract (a site may send
 * newest-first, oldest-first, or out of order), so min() is the only stable answer.
 */
[[nodiscard]] inline const ChapterItem* first_chapter(const std::vector<ChapterItem>& chapters) {
    const ChapterItem* first = nullptr;
    for (const auto& ch : chapters) {
        if (first == nullptr || ch.number < first->number) {
            first = &ch;
        }
    }
    return first;
}

namespace detail {

/**
 * \brief Detail chapter table column: label and fixed width (0 = stretch).
 *
 * One list drives both TableSetupColumn and TableSetColumnIndex, so moving a
 * column is a one-line edit here instead of nine scattered indices.
 */
struct ChapterColumn {
    const char* label;
    float width; // 0 = stretch
};

/// Cell roles; the value IS the ImGui column index.
enum class ChapterCell : std::size_t {
    kNumber = 0,
    kSkip,
    kTitle,
    kDate,
    kPages,
    kCached,
    kRead,
    kCbz,
    kCount,
};

/// Row order: the number and its skip toggle first, then the descriptive cells.
inline constexpr std::array<ChapterColumn, std::to_underlying(ChapterCell::kCount)> kChapterColumns{{
    {"#", 60.0f},
    {"Skip", 52.0f},
    {"Title", 0.0f},
    {"Date", 95.0f},
    {"Pages", 95.0f},
    {"Cached", 75.0f},
    {"Read", 52.0f},
    {"CBZ", 60.0f},
}};

} // namespace detail

/**
 * \brief Read a JSON string-list field (or a bare string) as a vector of names.
 */
[[nodiscard]] inline std::vector<std::string> json_string_list(const glz::generic::object_t& obj, const char* key) {
    std::vector<std::string> out;
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return out;
    }
    if (const auto* s = std::get_if<std::string>(&it->second.data); s != nullptr) {
        if (!s->empty()) {
            out.push_back(*s);
        }
        return out;
    }
    if (!it->second.is_array()) {
        return out;
    }
    for (const auto& el : it->second.get_array()) {
        if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr && !s->empty()) {
            out.push_back(*s);
        }
    }
    return out;
}

/**
 * \brief Join names with ", " for one-line display.
 */
[[nodiscard]] inline std::string join_names(const std::vector<std::string>& names) {
    std::string joined;
    for (const auto& name : names) {
        if (!joined.empty()) {
            joined += ", ";
        }
        joined += name;
    }
    return joined;
}

/**
 * \brief Join a JSON string-list field (or a bare string) with ", ".
 */
[[nodiscard]] inline std::string json_join_strings(const glz::generic::object_t& obj, const char* key) {
    return join_names(json_string_list(obj, key));
}

} // namespace dgui
