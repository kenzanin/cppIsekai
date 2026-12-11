#pragma once

#include "app_state.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace dgui {

/**
 * \brief Normalized manga metadata loaded from GET /api/detail/<plugin>/<id>.
 */
struct DetailMetadata {
    std::string name;
    std::string cover;
    std::string cover_path;
    std::string status;
    std::string authors;
    std::string artists;
    std::string tags;
    std::string synopsis;
    std::string release_at;
    int status_flags = 0;
    bool cached = false;
    bool is_novel = false;
    bool has_position = false;
    double pos_ch = 0.0;
    int pos_page = 0;
};

/**
 * \brief One chapter row loaded from GET /api/chapters/<plugin>/<id> and POST /chapter/state.
 */
struct ChapterItem {
    std::string id;
    double number = 0.0;
    std::string number_text;
    std::string title;
    std::string release_at;
    std::string date_text;
    bool is_read = false;
    bool is_skipped = false;
    int read_pages = 0;
    int total_pages = 0;
    int cached_pages = 0;
    bool action_pending = false;
};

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
 * \brief Cache/export directory stem for a chapter number (ch003, ch01.5).
 *        Mirrors the cache layout, so a chapter dir is the export sub-slug.
 */
[[nodiscard]] inline std::string chapter_dir_slug(double number) {
    if (!(number >= 0.0) || number > 9999.0) {
        return "chx";
    }
    const auto whole = static_cast<long long>(number);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "ch%03lld", whole);
    std::string out(buf);
    const double frac = number - static_cast<double>(whole);
    if (frac > 1e-9) {
        char fbuf[16];
        std::snprintf(fbuf, sizeof(fbuf), "%.3f", frac); // -> "0.500"
        std::string tail(fbuf + 1);                       // -> ".500"
        while (!tail.empty() && tail.back() == '0') {
            tail.pop_back();
        }
        out += tail;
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

/**
 * \brief One alt-title candidate from a source (`alt_titles` entry, or the source's main title).
 */
struct AltTitle {
    std::string title;
    std::string lang;
    bool main = false;
};

/**
 * \brief One enrichment source's candidate payload: detail fields or candidate cover URLs.
 */
struct EnrichCandidate {
    std::string source; // enrichment plugin id (also the image referer the covers need)
    std::string name;   // display name
    bool ok = false;
    bool cached = false;
    std::string error;
    std::string title;
    std::string synopsis;
    std::string cover;
    std::vector<std::string> authors;
    std::vector<std::string> artists;
    std::vector<std::string> tags;
    std::vector<AltTitle> alt_titles;
    std::vector<std::string> covers;
};

/**
 * \brief Fields merged into the stored `chosen` enrichment overlay (POST /api/enrichment/chosen).
 */
struct ChosenPatch {
    std::vector<std::pair<std::string, std::string>> fields;             // title, synopsis, cover
    std::vector<std::pair<std::string, std::vector<std::string>>> lists; // author, artist, tags_add
    std::vector<std::string> remove;                                     // keys to drop (empty toggle -> undefined)
};

/**
 * \brief The stored `chosen` overlay, parsed for chip highlighting in the picker.
 */
struct ChosenNow {
    std::string title;
    std::string synopsis;
    std::vector<std::string> author;
    std::vector<std::string> artist;
    std::vector<std::string> tags_add;
};

/**
 * \brief Read the stored overlay's scalar/list fields ("{}" and junk yield an empty ChosenNow).
 */
[[nodiscard]] inline ChosenNow parse_chosen(const std::string& json) {
    ChosenNow out;
    glz::generic parsed;
    if (json.empty() || glz::read_json(parsed, json) != glz::error_code::none || !parsed.is_object()) {
        return out;
    }
    const auto& obj = parsed.get_object();
    out.title = json_str(obj, "title");
    out.synopsis = json_str(obj, "synopsis");
    out.author = json_string_list(obj, "author");
    out.artist = json_string_list(obj, "artist");
    out.tags_add = json_string_list(obj, "tags_add");
    return out;
}

/**
 * \brief The overlay list behind a chip key ("author", "artist", "tags_add"); null for unknown keys.
 */
[[nodiscard]] inline const std::vector<std::string>* chosen_list(const ChosenNow& now, const std::string& key) {
    if (key == "author") {
        return &now.author;
    }
    if (key == "artist") {
        return &now.artist;
    }
    if (key == "tags_add") {
        return &now.tags_add;
    }
    return nullptr;
}

/**
 * \brief Dedupe key for merged wizard rows (ASCII lowercase alnum words).
 *        ponytail: no Unicode folding -- the Web uses \\p{L}; plugin names are ASCII enough.
 */
[[nodiscard]] inline std::string wizard_key(std::string_view text) {
    std::string out;
    bool pending_space = false;
    for (const unsigned char c : text) {
        if (std::isalnum(c) != 0) {
            if (pending_space && !out.empty()) {
                out.push_back(' ');
            }
            pending_space = false;
            out.push_back(static_cast<char>(std::tolower(c)));
        } else {
            pending_space = true;
        }
    }
    return out;
}

/**
 * \brief One merged wizard row: the value plus the source it came from ("source" = website default).
 */
struct WizardItem {
    std::string text;
    std::string source;
};

/**
 * \brief One merged alt-title row (main titles sort first, as in the Web wizard).
 */
struct WizardTitle {
    std::string title;
    std::string lang;
    std::string source;
    bool main = false;
};

/**
 * \brief Merge every source's alt titles (main title included) in source order, normalized dedupe.
 */
[[nodiscard]] inline std::vector<WizardTitle> merged_titles(const std::vector<EnrichCandidate>& cands) {
    std::vector<WizardTitle> out;
    std::vector<std::string> seen;
    const auto push = [&out, &seen](const std::string& raw, const std::string& lang, bool main,
                                    const std::string& source) {
        const std::string key = wizard_key(raw);
        if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end()) {
            return;
        }
        seen.push_back(key);
        out.push_back(WizardTitle{raw, lang, source, main});
    };
    for (const auto& cand : cands) {
        if (!cand.ok) {
            continue;
        }
        if (!cand.title.empty()) {
            push(cand.title, {}, true, cand.source);
        }
        for (const auto& alt : cand.alt_titles) {
            push(alt.title, alt.lang, alt.main, cand.source);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const WizardTitle& a, const WizardTitle& b) {
        return a.main && !b.main;
    });
    return out;
}

/**
 * \brief Merge one name list field across sources, normalized dedupe, source order kept.
 */
[[nodiscard]] inline std::vector<WizardItem> merged_names(const std::vector<EnrichCandidate>& cands, bool artists,
                                                          bool tags) {
    std::vector<WizardItem> out;
    std::vector<std::string> seen;
    for (const auto& cand : cands) {
        if (!cand.ok) {
            continue;
        }
        const auto& list = tags ? cand.tags : (artists ? cand.artists : cand.authors);
        for (const auto& name : list) {
            const std::string key = wizard_key(name);
            if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end()) {
                continue;
            }
            seen.push_back(key);
            out.push_back(WizardItem{name, cand.source});
        }
    }
    return out;
}

/**
 * \brief Every distinct synopsis text across sources, source order kept.
 */
[[nodiscard]] inline std::vector<WizardItem> merged_synopses(const std::vector<EnrichCandidate>& cands) {
    std::vector<WizardItem> out;
    std::vector<std::string> seen;
    for (const auto& cand : cands) {
        if (!cand.ok || cand.synopsis.empty()) {
            continue;
        }
        const std::string key = wizard_key(cand.synopsis);
        if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
            continue;
        }
        seen.push_back(key);
        out.push_back(WizardItem{cand.synopsis, cand.source});
    }
    return out;
}

/**
 * \brief Parse one GET /api/enrichment/<id>/<kind> envelope into a candidate; false fills err.
 */
[[nodiscard]] inline bool parse_enrichment_candidate(const std::string& body, std::string source_id,
                                                     std::string display_name, bool covers_kind,
                                                     EnrichCandidate& out, std::string& err) {
    out = EnrichCandidate{};
    out.source = std::move(source_id);
    out.name = std::move(display_name);
    glz::generic parsed;
    if (glz::read_json(parsed, body) != glz::error_code::none || !parsed.is_object()) {
        err = "Invalid JSON response from enrichment source";
        out.error = err;
        return false;
    }
    const auto& root = parsed.get_object();
    out.cached = json_bool(root, "cached", false);
    const auto data_it = root.find("data");
    if (!json_bool(root, "ok", false)) {
        err = json_str(root, "error", "Enrichment source failed");
        out.error = err;
        return false;
    }
    if (data_it == root.end() || !data_it->second.is_object()) {
        err = "Enrichment source returned no data";
        out.error = err;
        return false;
    }
    const auto& d = data_it->second.get_object();
    out.cover = json_str(d, "cover");
    if (covers_kind) {
        const auto covers_it = d.find("covers");
        if (covers_it != d.end() && covers_it->second.is_array()) {
            for (const auto& el : covers_it->second.get_array()) {
                if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr && !s->empty()) {
                    out.covers.push_back(*s);
                }
            }
        }
        if (out.covers.empty()) {
            err = "No cover candidates";
            out.error = err;
            return false;
        }
    } else {
        out.title = json_str(d, "title");
        if (out.title.empty()) {
            out.title = json_str(d, "name"); // scraper envelope spelling
        }
        out.synopsis = json_str(d, "synopsis");
        if (out.synopsis.empty()) {
            out.synopsis = json_str(d, "description"); // site envelope spelling
        }
        out.authors = json_string_list(d, "authors");
        out.artists = json_string_list(d, "artists");
        out.tags = json_string_list(d, "tags");
        // alt_titles: plain strings or {title, lang, main} entries (both plugin shapes)
        if (const auto alts = d.find("alt_titles"); alts != d.end() && alts->second.is_array()) {
            for (const auto& el : alts->second.get_array()) {
                AltTitle t;
                if (const auto* s = std::get_if<std::string>(&el.data); s != nullptr) {
                    t.title = *s;
                } else if (el.is_object()) {
                    const auto& eo = el.get_object();
                    t.title = json_str(eo, "title");
                    t.lang = json_str(eo, "lang");
                    t.main = json_bool(eo, "main", false);
                }
                if (!t.title.empty()) {
                    out.alt_titles.push_back(std::move(t));
                }
            }
        }
        if (out.title.empty() && out.synopsis.empty() && out.tags.empty() && out.cover.empty()) {
            err = "Empty detail candidate";
            out.error = err;
            return false;
        }
    }
    out.ok = true;
    err.clear();
    return true;
}

/**
 * \brief Extract the stored `chosen` overlay from a GET /api/detail envelope ("{}" when absent).
 */
[[nodiscard]] inline std::string enrichment_chosen_json(const std::string& detail_body) {
    glz::generic parsed;
    if (glz::read_json(parsed, detail_body) != glz::error_code::none || !parsed.is_object()) {
        return "{}";
    }
    const auto& root = parsed.get_object();
    const auto e = root.find("enrichment");
    if (e == root.end() || !e->second.is_object()) {
        return "{}";
    }
    const auto& eo = e->second.get_object();
    const auto c = eo.find("chosen");
    if (c == eo.end() || !c->second.is_object()) {
        return "{}";
    }
    return glz::write_json(c->second).value_or("{}");
}

/**
 * \brief Merge a patch over the existing chosen overlay (full-overwrite POST keeps the other keys).
 */
[[nodiscard]] inline std::string chosen_json_merged(const std::string& existing_json, const ChosenPatch& patch) {
    glz::generic::object_t obj;
    glz::generic existing;
    if (!existing_json.empty() && glz::read_json(existing, existing_json) == glz::error_code::none &&
        existing.is_object()) {
        obj = existing.get_object();
    }
    for (const auto& [key, value] : patch.fields) {
        obj[key].data = value;
    }
    for (const auto& [key, values] : patch.lists) {
        glz::generic::array_t arr;
        arr.reserve(values.size());
        for (const auto& v : values) {
            glz::generic el;
            el.data = v;
            arr.push_back(std::move(el));
        }
        obj[key].data = std::move(arr);
    }
    for (const auto& key : patch.remove) {
        obj.erase(key); // full-overwrite POST: an empty toggle drops the key like the Web wizard
    }
    glz::generic out;
    out.data = std::move(obj);
    return glz::write_json(out).value_or("{}");
}

/**
 * \brief Build the POST /api/enrichment/chosen body around an already merged chosen object.
 */
[[nodiscard]] inline std::string chosen_request_body(const std::string& plugin, const std::string& slug,
                                                     const std::string& chosen_json) {
    glz::generic root;
    auto& obj = root.data.emplace<glz::generic::object_t>();
    obj["plugin"].data = plugin;
    obj["slug"].data = slug;
    glz::generic chosen;
    if (glz::read_json(chosen, chosen_json) != glz::error_code::none || !chosen.is_object()) {
        chosen.data = glz::generic::object_t{};
    }
    obj["chosen"] = std::move(chosen);
    return glz::write_json(root).value_or(std::string{});
}

/**
 * \brief Manga detail and chapter list view backed by /api/detail, /api/chapters, /api/refresh, /export/cbz,
 *        /api/library/pin, /api/library/remove, /chapter/{flags,<id>/skip}, and /api/enrichment.
 */
class DetailView {
public:
    /**
     * \brief Render the detail header, metadata card, chapter filter bar, and chapter table.
     */
    void render(AppState& state);

    /**
     * \brief Drain finished background work into shared state. Call once per frame,
     *        not only while Detail is on screen: a user who leaves Detail mid-flight
     *        must still see the migration banner drop (REQ-DGUI-33).
     * \return true when it navigated away to Library (the caller stops rendering).
     */
    bool sync(AppState& state);

private:
    void load_manga(const HttpClient& client, const SelectedManga& target, std::uint64_t gen);
    void refresh_manga(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    void clear_image_cache(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    // `chapter_slug` empty exports the whole manga; "chNNN" exports one chapter.
    void export_cbz(const HttpClient& client, const std::string& plugin, const std::string& id,
                    const std::string& chapter_slug, std::uint64_t gen);
    void remove_manga(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);
    void add_to_library(const HttpClient& client, const std::string& plugin, const std::string& id,
                        const std::string& name, const std::string& cover, std::uint64_t gen);
    // dgui-migrate-via-search: replace state.migrate_from with this candidate.
    // No generation: the outcome lands in AppState even after the user walks away.
    void migrate_here(AppState& state);
    void toggle_skip(const HttpClient& client, const std::string& plugin, const std::string& id,
                     const std::string& chapter_id, bool next_skipped, std::uint64_t gen);
    void toggle_read(const HttpClient& client, const std::string& plugin, const std::string& id,
                     const std::string& chapter_id, bool next_read, std::uint64_t gen);
    void set_all_read(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_read,
                      std::uint64_t gen);
    // REQ-DGUI-36: re-read the per-chapter counters while the prefetch worker is
    // still filling them. One POST /chapter/state for the whole table.
    void poll_counters(const HttpClient& client, const std::string& plugin, const std::string& id,
                       std::uint64_t gen);

public:
    /** \brief True while the counters poll is still following the prefetch worker.
     *
     *  The event-driven loop sleeps on glfwWaitEvents, so the poll needs its own
     *  wake-up: main.cpp asks for frames while this is true. */
    [[nodiscard]] bool counters_polling() const {
        std::lock_guard lock(mutex_);
        return counters_armed_ || poll_in_flight_;
    }

private:
    void set_pinned(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_pinned,
                    std::uint64_t gen);
    void set_dim(const HttpClient& client, const std::string& plugin, const std::string& id, bool next_dim,
                 std::uint64_t gen);
    // kind: 1 = alt detail candidates, 2 = alt cover candidates.
    void open_enrich(const HttpClient& client, const std::string& plugin, const std::string& id, int kind,
                     std::uint64_t gen);
    void apply_chosen(const HttpClient& client, const std::string& plugin, const std::string& id, ChosenPatch patch,
                      std::string label, std::uint64_t gen);
    void reset_cover(const HttpClient& client, const std::string& plugin, const std::string& id, std::uint64_t gen);

    mutable std::mutex mutex_;
    std::uint64_t request_gen_ = 0;
    std::string loaded_plugin_;
    std::string loaded_id_;
    bool loading_ = false;
    bool refreshing_ = false;
    bool exporting_ = false;
    std::string exporting_chapter_;
    bool removing_ = false;
    bool adding_ = false;
    bool bulk_flag_pending_ = false;
    bool has_online_update_ = false;
    bool last_online_ = false;
    // Last resync generation this view reacted to (REQ-DGUI-37).
    std::uint64_t resync_seen_ = 0;
    bool mark_library_dirty_ = false;
    bool navigate_to_library_ = false;
    bool in_library_ = false;
    bool pinned_ = false;
    bool dim_pending_ = false;
    bool pin_pending_ = false;
    bool sort_desc_ = true;
    bool hide_read_ = false;
    bool migrating_ = false; // POST /api/migrate in flight (Migrate here)
    // dgui-migrate-clears-pending: the worker never writes AppState, so the
    // outcome waits here until the render thread applies it (REQ-DGUI-32).
    bool has_migration_result_ = false;
    bool migration_ok_ = false;
    // Failure text carried with the outcome so Search can show the cause instead
    // of a banner that only says the migration is pending.
    std::string migration_error_;
    // The pair POSTed to /api/migrate. The outcome only drops a pending source
    // that still matches it, so cancelling and starting another migration while
    // the first POST is in flight cannot clear the new one.
    std::string migrated_from_plugin_;
    std::string migrated_from_id_;
    int enrich_kind_ = 0; // 0 closed, 1 alt detail, 2 alt cover
    bool enrich_busy_ = false;
    bool focus_picker_ = false; // SetNextWindowFocus once, on the open frame
    std::string enrich_error_;
    std::string chosen_json_ = "{}"; // stored overlay, merged into every POST (it is full-overwrite)
    std::vector<EnrichCandidate> enrich_cands_;
    std::string error_;
    std::string status_msg_;
    DetailMetadata detail_;
    std::vector<ChapterItem> chapters_;
    // REQ-DGUI-36: armed by a reader position save, cleared when Detail is left.
    // The prefetch worker keeps writing after the save returns, so one reload
    // cannot observe the files; this polls until the counters stop moving.
    bool counters_armed_ = false;
    bool poll_in_flight_ = false;
    std::chrono::steady_clock::time_point last_move_{}; // last poll that saw the counters advance
    std::chrono::steady_clock::time_point last_poll_{};
    char filter_buf_[256] = {};
    BackgroundWorker worker_;
};

} // namespace dgui
