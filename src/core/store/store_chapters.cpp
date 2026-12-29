#include "parse_num.hpp"
#include "store_busy.hpp"
#include <spdlog/spdlog.h>
#include "store.hpp"
#include "store_internal.hpp"

#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

using namespace sqlite_orm;


// --- chapter-store (chapter-state): identity rows + per-chapter flag bitfield ---

namespace {

// store-contention C3: stable-across-rebuilds seed fingerprint (FNV-1a, NOT
// std::hash) so the plugin_state value compares after restarts. Covers id,
// number, title, url -- the fields the upsert would rewrite.
std::string chapters_fingerprint(const std::vector<ChapterSeed>& rows) {
    std::uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](unsigned char c) { h ^= c; h *= 1099511628211ULL; };
    const auto mix_str = [&mix](const std::string& s, unsigned char sep) {
        for (char c : s) {
            mix(static_cast<unsigned char>(c));
        }
        mix(sep);
    };
    for (const auto& r : rows) {
        mix_str(r.chapter_id, 0x1f);
        mix_str(std::to_string(r.number), 0x1f);
        mix_str(r.sort_key, 0x1b);
        mix_str(r.title, 0x1e);
        mix_str(r.url, 0x1d);
        mix_str(r.release_at, 0x1c);
    }
    return std::to_string(rows.size()) + ":" + std::to_string(h);
}

} // namespace

// Plugin-determined chapter order: sort_key when present (non-empty), else number + chapter_id.
// Keeps plugin intent (e.g. 6-1 before 6-2) instead of host-side number collisions.
static bool chapter_sort_less(const ChapterSeed& a, const ChapterSeed& b) {
    bool a_has = !a.sort_key.empty();
    bool b_has = !b.sort_key.empty();
    if (a_has != b_has) {
        return a_has; // chapters with sort_key sort before those without
    }
    if (a_has) {
        return a.sort_key < b.sort_key;
    }
    if (a.number != b.number) {
        return a.number < b.number;
    }
    return a.chapter_id < b.chapter_id;
}

int Store::chapters_upsert(const std::string& plugin, const std::string& slug,
                            const std::vector<ChapterSeed>& rows) {
    const store_detail::OpTrace _op{"chapters_upsert"};
    if (plugin.empty() || slug.empty()) {
        return 0;
    }
    auto& st = impl_->storage;
    const std::int64_t now = std::time(nullptr);
    // library-ownership 1.2: unsaved pairs keep their identities in the
    // ephemeral store; same merge/short-circuit semantics, no SQLite rows.
    if (!saved_exists(plugin, slug)) {
        const std::string fp = chapters_fingerprint(rows);
        if (pair_chapters_fp_get(plugin, slug) == fp) {
            return 0;
        }
        auto& e = ephem_create(plugin, slug);
        std::unordered_set<std::string> keep_ids;
        std::unordered_set<double> keep_numbers;
        for (const auto& r : rows) {
            if (r.chapter_id.empty()) {
                continue;
            }
            keep_ids.insert(r.chapter_id);
            keep_numbers.insert(r.number);
            auto& c = e.chapters[r.chapter_id];
            const bool fresh = c.title.empty() && c.pages.empty() && c.flags == 0;
            (void)fresh;
            c.chapter_id = r.chapter_id;
            c.number = r.number;
            c.sort_key = r.sort_key;
            c.title = r.title;
            c.url = r.url;
            c.release_at = r.release_at;
            c.updated_at = now;
        }
        // folded duplicates only: an id the parse dropped whose NUMBER it still
        // lists (comik merges groups). Numbers past the parse's end stay -- a
        // truncated listing must not delete real rows.
        std::erase_if(e.chapters, [&](const auto& kv) {
            return !keep_ids.contains(kv.first) && keep_numbers.contains(kv.second.number);
        });
        pair_chapters_fp_set(plugin, slug, fp);
        return static_cast<int>(rows.size());
    }

    // an unchanged seed set would rewrite identical state (~100 ms mutexed).
    // Fingerprint lives on the master row (library-ownership 4.1); a lost
    // one only costs one redundant pass. Flags never appear here, so skipping
    // preserves them by construction.
    const std::string fp = chapters_fingerprint(rows);
    if (pair_chapters_fp_get(plugin, slug) == fp) {
        return 0;
    }
    // Reads happen BEFORE the write transaction: a deferred transaction that
    // reads and then writes upgrades its snapshot, and the upgrade surfaces as
    // an instant "database is locked" (SQLITE_BUSY_SNAPSHOT) whenever another
    // connection committed in between -- which is what wedged this method.
    auto existing = st.get_all<store_detail::ChapterEntity>(
        where(c(&store_detail::ChapterEntity::plugin) == plugin && c(&store_detail::ChapterEntity::slug) == slug));
    std::map<std::string, store_detail::ChapterEntity> known;
    for (auto& e : existing) {
        known.emplace(e.chapter_id, std::move(e));
    }
    std::vector<store_detail::ChapterEntity> writes;
    writes.reserve(rows.size());
    for (const auto& r : rows) {
        if (r.chapter_id.empty()) {
            continue;
        }
        if (auto it = known.find(r.chapter_id); it != known.end()) {
            auto e = it->second; // flags ride through untouched
            e.number = r.number;
            e.sort_key = r.sort_key;
            e.title = r.title;
            e.url = r.url;
            e.release_at = r.release_at;
            e.updated_at = now;
            writes.push_back(std::move(e));
            continue;
        }
        store_detail::ChapterEntity e{.plugin = plugin,
                                      .slug = slug,
                                      .chapter_id = r.chapter_id,
                                      .number = r.number,
                                      .title = r.title,
                                      .url = r.url,
                                      .release_at = r.release_at,
                                      .flags = 0,
                                      .read_max = 0,
                                      .updated_at = now,
                                      .sort_key = r.sort_key,
                                      };
        writes.push_back(std::move(e));
    }
    if (writes.empty()) {
        return 0;
    }
    store_detail::TxGuard tx{st};
    st.begin_transaction();
    for (auto& e : writes) {
        // composite-PK upsert for new rows; insert() misbinds NOT NULL cols here
        known.contains(e.chapter_id) ? st.update(e) : st.replace(e);
    }
    // same contract on the persistent path: drop ids the parse replaced at an
    // unchanged NUMBER (folded duplicates); rows beyond the parsed range stay.
    std::unordered_set<double> keep_numbers;
    std::unordered_set<std::string> keep_ids;
    for (const auto& e : writes) {
        keep_ids.insert(e.chapter_id);
        keep_numbers.insert(e.number);
    }
    for (const auto& [id, e] : known) {
        if (keep_ids.contains(id) || !keep_numbers.contains(e.number)) {
            continue;
        }
        st.remove_all<store_detail::ChapterEntity>(where(
            c(&store_detail::ChapterEntity::plugin) == plugin && c(&store_detail::ChapterEntity::slug) == slug &&
            c(&store_detail::ChapterEntity::chapter_id) == id));
    }
    tx.commit();
    pair_chapters_fp_set(plugin, slug, fp); // master column, post-commit (idempotent)
    return static_cast<int>(writes.size());
}

std::vector<ChapterSeed> Store::chapters_list(const std::string& plugin, const std::string& slug) {
    const store_detail::OpTrace _op{"chapters_list"};
    if (plugin.empty() || slug.empty()) {
        return {};
    }
    if (!saved_exists(plugin, slug)) {
        std::vector<ChapterSeed> out;
        if (auto* e = ephem_find(plugin, slug); e != nullptr) {
            out.reserve(e->chapters.size());
            for (const auto& [id, c] : e->chapters) {
                // A page-list write mints a bare identity (chapter_pages_replace);
                // it is not a parsed row, and listing it would hide the real
                // chapters and make prev/next resolve to nothing.
                if (c.number == 0 && c.title.empty() && c.url.empty() && c.release_at.empty()) {
                    continue;
                }
                out.push_back(ChapterSeed{.chapter_id = id,
                                          .number = c.number,
                                          .title = c.title,
                                          .url = c.url,
                                          .release_at = c.release_at,
                                          .flags = c.flags,
                                          .sort_key = c.sort_key,
                                          });
            }
            // sort_key first when present (plugin-determined order); fall back to number + chapter_id
            std::ranges::sort(out, chapter_sort_less);
        }
        return out;
    }
    auto rows = impl_->storage.get_all<store_detail::ChapterEntity>(
        where(c(&store_detail::ChapterEntity::plugin) == plugin && c(&store_detail::ChapterEntity::slug) == slug));
    std::vector<ChapterSeed> out;
    out.reserve(rows.size());
    for (const auto& r : rows) {
        out.push_back(ChapterSeed{.chapter_id = r.chapter_id,
                                  .number = r.number,
                                  .sort_key = r.sort_key,
                                  .title = r.title,
                                  .url = r.url,
                                  .release_at = r.release_at,
                                  .flags = r.flags,
                                  });
    }
    std::ranges::sort(out, chapter_sort_less);
    return out;
}

std::vector<std::string> Store::chapter_pages_urls(const std::string& plugin, const std::string& slug,
                                                   const std::string& chapter_id) {
    const store_detail::OpTrace _op{"chapter_pages_urls"};
    if (plugin.empty() || slug.empty() || chapter_id.empty()) {
        return {};
    }
    if (!saved_exists(plugin, slug)) {
        auto* e = ephem_find(plugin, slug);
        if (e == nullptr) {
            return {};
        }
        auto it = e->chapters.find(chapter_id);
        if (it == e->chapters.end()) {
            return {};
        }
        std::vector<std::string> out;
        for (const auto& [idx, url] : it->second.pages) {
            const auto i = static_cast<std::size_t>(idx);
            if (out.size() <= i) {
                out.resize(i + 1);
            }
            out[i] = url;
        }
        return out;
    }
    auto rows = impl_->storage.get_all<store_detail::ChapterPageEntity>(
        where(c(&store_detail::ChapterPageEntity::plugin) == plugin &&
              c(&store_detail::ChapterPageEntity::slug) == slug &&
              c(&store_detail::ChapterPageEntity::chapter_id) == chapter_id),
        order_by(&store_detail::ChapterPageEntity::idx));
    std::vector<std::string> out;
    out.reserve(rows.size());
    for (auto& r : rows) {
        out.push_back(std::move(r.url));
    }
    return out;
}

void Store::chapter_pages_replace(const std::string& plugin, const std::string& slug, const std::string& chapter_id,
                                  const std::vector<std::string>& urls) {
    const store_detail::OpTrace _op{"chapter_pages_replace"};
    if (plugin.empty() || slug.empty() || chapter_id.empty()) {
        return;
    }
    auto& st = impl_->storage;
    if (!saved_exists(plugin, slug)) {
        auto& c = ephem_create(plugin, slug).chapters[chapter_id];
        if (c.chapter_id.empty()) {
            c.chapter_id = chapter_id;
        }
        c.pages.clear();
        for (std::size_t i = 0; i < urls.size(); ++i) {
            c.pages[static_cast<int>(i)] = urls[i];
        }
        return;
    }

    store_detail::TxGuard tx{st};
    st.begin_transaction();
    st.remove_all<store_detail::ChapterPageEntity>(
        where(c(&store_detail::ChapterPageEntity::plugin) == plugin &&
              c(&store_detail::ChapterPageEntity::slug) == slug &&
              c(&store_detail::ChapterPageEntity::chapter_id) == chapter_id));
    for (std::size_t i = 0; i < urls.size(); ++i) {
        st.replace(store_detail::ChapterPageEntity{.plugin = plugin,
                                                  .slug = slug,
                                                  .chapter_id = chapter_id,
                                                  .idx = static_cast<int>(i),
                                                  .url = urls[i],
                                                  });
    }
    tx.commit();
    // A re-parse can move the completion threshold under an already-recorded
    // read_max (dedupe shrinks the list, a late parse adds pages). Nothing
    // bumps progress at that point, so the read bit stayed stale. Re-check it
    // here: bump with page=0 only re-evaluates max(read_max, 0) against the
    // fresh count, and returns early when the chapter is already read.
    chapter_read_max_bump(plugin, slug, chapter_id, 0);
}

