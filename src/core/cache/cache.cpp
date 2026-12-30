#include "core/cache/sha1.hpp"
#include <spdlog/spdlog.h>
#include "core/cache/cache.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <ranges>



#include "cache_internal.hpp"

namespace fs = std::filesystem;

namespace cache {

namespace {

// Legacy v3 layout: a chapter id whose last 8 chars held a path separator
// (fanfox .../v02/c013.3 -> id8 "2/c013.3") was written as nested dirs
// ch013-2/c013.3/pNNN. Flatten to ch013-2_c013.3 so counters/export see one
// directory; also absorb ch000-<suffix> duplicates (fractional ch query parsed
// as 0) into the highest nonzero sibling with the same suffix.
void migrate_nested_chapter_dirs(const fs::path& root) {
    std::error_code ec;
    const fs::path img = root / "img";
    if (!fs::is_directory(img, ec)) {
        return;
    }
    for (const auto& ns : fs::directory_iterator(img, ec)) {
        if (ec) {
            break;
        }
        std::error_code e;
        if (!ns.is_directory(e)) {
            continue;
        }
        const fs::path manga = ns.path() / "manga";
        if (!fs::is_directory(manga, e)) {
            continue;
        }
        for (const auto& slugdir : fs::directory_iterator(manga, e)) {
            if (e) {
                break;
            }
            if (!slugdir.is_directory(e)) {
                continue;
            }
            const fs::path& dir = slugdir.path();
            std::vector<fs::path> chdirs;
            for (const auto& ch : fs::directory_iterator(dir, e)) {
                if (e) {
                    break;
                }
                if (ch.is_directory(e) && ch.path().filename().string().starts_with("ch")) {
                    chdirs.push_back(ch.path());
                }
            }
            for (const auto& chdir : chdirs) {
                bool nested = false;
                std::error_code ne;
                for (const auto& child : fs::directory_iterator(chdir, ne)) {
                    if (ne) {
                        break;
                    }
                    if (child.is_directory(ne)) {
                        nested = true;
                        break;
                    }
                }
                if (!nested) {
                    continue;
                }
                std::vector<fs::path> files;
                std::error_code re;
                for (fs::recursive_directory_iterator it(chdir, fs::directory_options::skip_permission_denied, re), end{};
                     !re && it != end; it.increment(re)) {
                    std::error_code fe;
                    if (it->is_regular_file(fe) && !fe) {
                        files.push_back(it->path());
                    }
                }
                for (const auto& f : files) {
                    const auto rel = fs::relative(f, dir, re);
                    if (re) {
                        continue;
                    }
                    std::string flat = rel.parent_path().generic_string();
                    std::ranges::replace(flat, '/', '_');
                    const fs::path to = dir / flat / f.filename();
                    if (f == to) {
                        continue;
                    }
                    std::error_code me;
                    fs::create_directories(to.parent_path(), me);
                    fs::rename(f, to, me);
                    if (me) {
                        std::error_code ce;
                        fs::copy_file(f, to, fs::copy_options::overwrite_existing, ce);
                        if (!ce) {
                            fs::remove(f, me);
                        }
                    }
                }
                fs::remove_all(chdir, re);
            }
            std::map<std::string, std::vector<std::pair<int, fs::path>>> groups;
            std::error_code ge;
            for (const auto& ch : fs::directory_iterator(dir, ge)) {
                if (ge) {
                    break;
                }
                if (!ch.is_directory(ge)) {
                    continue;
                }
                const std::string name = ch.path().filename().string();
                if (!name.starts_with("ch")) {
                    continue;
                }
                std::size_t pos = 2;
                int num = 0;
                bool any = false;
                while (pos < name.size() && name[pos] >= '0' && name[pos] <= '9') {
                    any = true;
                    num = (num * 10) + (name[pos] - '0');
                    ++pos;
                }
                const auto dash = name.find('-', pos);
                if (!any || dash == std::string::npos) {
                    continue;
                }
                groups[name.substr(dash + 1)].emplace_back(num, ch.path());
            }
            for (auto& [suffix, vec] : groups) {
                if (vec.size() < 2) {
                    continue;
                }
                auto best =
                    std::ranges::max_element(vec, [](const auto& a, const auto& b) { return a.first < b.first; });
                if (best->first <= 0) {
                    continue;
                }
                const fs::path target = best->second;
                for (const auto& [num, path] : vec) {
                    if (path == target || num != 0) {
                        continue;
                    }
                    std::vector<fs::path> files;
                    std::error_code re;
                    for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, re), end{};
                         !re && it != end; it.increment(re)) {
                        std::error_code fe;
                        if (it->is_regular_file(fe) && !fe) {
                            files.push_back(it->path());
                        }
                    }
                    for (const auto& f : files) {
                        const auto rel = fs::relative(f, path, re);
                        if (re) {
                            continue;
                        }
                        std::string flat = rel.parent_path().generic_string();
                        std::ranges::replace(flat, '/', '_');
                        const fs::path to = target / flat / f.filename();
                        std::error_code me;
                        fs::create_directories(to.parent_path(), me);
                        fs::rename(f, to, me);
                        if (me) {
                            std::error_code ce;
                            fs::copy_file(f, to, fs::copy_options::overwrite_existing, ce);
                            if (!ce) {
                                fs::remove(f, me);
                            }
                        }
                    }
                    fs::remove_all(path, re);
                }
            }
        }
    }
}

} // namespace

Cache::Cache(Config conf, Fetcher fetch, NsResolver ns)
    : conf_(std::move(conf)), fetch_(std::move(fetch)), ns_(std::move(ns)) {
    img_fetch_ = [this](const std::string& key, const std::string& plugin) -> ImgFetchResult {
        if (!fetch_) return {{}, {"fetch_unavailable","image fetcher unavailable",500,0}};
        auto b = fetch_(key, plugin);
        if (b) return {*b, {}};
        return {{}, {"fetch_failed","image fetch failed (see logs)",502,0}};
    };
    // Boot rebuild (design D1): every file on disk counts toward the cap and
    // keeps serving; mtime order seeds the recency ticks. The walk is the whole
    // root tree (D3) -- structured <plugin>/<slug>/... pools index alongside the
    // flat sha fallback with no special casing.
    const fs::path root(conf_.root);

    std::error_code ec;
    for (const char* kind : {"img"}) {
        fs::create_directories(root / kind, ec);
    }
    std::vector<fs::path> stale; // rollback copies left by earlier boots
    for (const fs::directory_entry& e : fs::directory_iterator(root, ec)) {
        if (e.path().filename().string().starts_with(".legacy-")) {
            stale.push_back(e.path());
        }
    }
    for (const fs::path& p : stale) {
        std::error_code rec;
        fs::remove_all(p, rec);
    }

    // One-time purge (D4): a pure sha-flat img/api tree is v1 residue. Move it
    // aside under .legacy- (rollback copy); the next boot's sweep deletes it.
    // The stamp keeps this to the first v2 boot -- later sha files are the live
    // context-free fallback, not residue.
    const fs::path stamp = root / ".cache-v2";
    if (!fs::exists(stamp, ec)) {
        if (internal::legacy_v1(root)) {
            for (const char* kind : {"img"}) {
                std::error_code rec;
                const fs::path from = root / kind;
                if (fs::exists(from, rec)) {
                    fs::rename(from, root / (std::string(".legacy-") + kind), rec);
                }
            }
        }
        std::ofstream marker(stamp, std::ios::binary); // v2 era begins: never purge again
    }

    // Namespace cutover: <root>/img/<dir> is keyed by the plugin display name
    // (cache::cache_ns) instead of the plugin id, so every existing id-keyed
    // directory is stale by definition. Move the whole img pool aside once --
    // the next boot's sweep above deletes it. A cold cache is the accepted
    // cost; there is no id -> name migration to get wrong. Guarded on ns_:
    // without a resolver the id IS the namespace, so those pools are live.
    const fs::path ns_stamp = root / ".cache-ns-name";
    if (ns_ && !fs::exists(ns_stamp, ec)) {
        std::error_code rec;
        const fs::path from = root / "img";
        if (fs::exists(from, rec)) {
            fs::rename(from, root / ".legacy-img", rec);
        }
        fs::create_directories(root / "img", rec);
        std::ofstream marker(ns_stamp, std::ios::binary);
    }

    // Slug-dir cutover: manga folders are now "<slug40>-<sha1-8>" (uniform
    // bound, collision-safe); pre-v4 folders carry the raw slug. One-shot
    // aside, next boot's .legacy sweep deletes it. A cold image cache is the
    // accepted cost; every file is refetchable and DB rows keep the URLs.
    const fs::path v4_stamp = root / ".cache-v4-slugdir";
    if (!fs::exists(v4_stamp, ec)) {
        std::error_code rec;
        const fs::path from = root / "img";
        if (fs::exists(from, rec)) {
            fs::rename(from, root / ".legacy-img", rec);
        }
        fs::create_directories(root / "img", rec);
        std::ofstream marker(v4_stamp, std::ios::binary);
    }

    migrate_nested_chapter_dirs(root);

    // The walk is the slow part of a large cache. Stamps above stay on the
    // caller (a later request must not race the cutover); indexing does not.
    scan_ = std::thread([this] {
        index_tree();
        scan_done_.store(true, std::memory_order_release);
    });
}

Cache::~Cache() {
    if (scan_.joinable()) {
        scan_.join();
    }
}

Cache::Cache(Config conf, ImgFetcher fetch, NsResolver ns)
    : conf_(std::move(conf)), img_fetch_(std::move(fetch)), ns_(std::move(ns)) {
    fetch_ = [this](const std::string& key, const std::string& plugin) -> std::optional<std::string> {
        if (!img_fetch_) return std::nullopt;
        auto r = img_fetch_(key, plugin);
        return r.body;
    };
    // Boot rebuild (design D1): every file on disk counts toward the cap and
    // keeps serving; mtime order seeds the recency ticks. The walk is the whole
    // root tree (D3) -- structured <plugin>/<slug>/... pools index alongside the
    // flat sha fallback with no special casing.
    const fs::path root(conf_.root);

    std::error_code ec;
    for (const char* kind : {"img"}) {
        fs::create_directories(root / kind, ec);
    }
    std::vector<fs::path> stale; // rollback copies left by earlier boots
    for (const fs::directory_entry& e : fs::directory_iterator(root, ec)) {
        if (e.path().filename().string().starts_with(".legacy-")) {
            stale.push_back(e.path());
        }
    }
    for (const fs::path& p : stale) {
        std::error_code rec;
        fs::remove_all(p, rec);
    }

    // One-time purge (D4): a pure sha-flat img/api tree is v1 residue. Move it
    // aside under .legacy- (rollback copy); the next boot's sweep deletes it.
    // The stamp keeps this to the first v2 boot -- later sha files are the live
    // context-free fallback, not residue.
    const fs::path stamp = root / ".cache-v2";
    if (!fs::exists(stamp, ec)) {
        if (internal::legacy_v1(root)) {
            for (const char* kind : {"img"}) {
                std::error_code rec;
                const fs::path from = root / kind;
                if (fs::exists(from, rec)) {
                    fs::rename(from, root / (std::string(".legacy-") + kind), rec);
                }
            }
        }
        std::ofstream marker(stamp, std::ios::binary); // v2 era begins: never purge again
    }

    // Namespace cutover: <root>/img/<dir> is keyed by the plugin display name
    // (cache::cache_ns) instead of the plugin id, so every existing id-keyed
    // directory is stale by definition. Move the whole img pool aside once --
    // the next boot's sweep above deletes it. A cold cache is the accepted
    // cost; there is no id -> name migration to get wrong. Guarded on ns_:
    // without a resolver the id IS the namespace, so those pools are live.
    const fs::path ns_stamp = root / ".cache-ns-name";
    if (ns_ && !fs::exists(ns_stamp, ec)) {
        std::error_code rec;
        const fs::path from = root / "img";
        if (fs::exists(from, rec)) {
            fs::rename(from, root / ".legacy-img", rec);
        }
        fs::create_directories(root / "img", rec);
        std::ofstream marker(ns_stamp, std::ios::binary);
    }

    // Slug-dir cutover: manga folders are now "<slug40>-<sha1-8>" (uniform
    // bound, collision-safe); pre-v4 folders carry the raw slug. One-shot
    // aside, next boot's .legacy sweep deletes it. A cold image cache is the
    // accepted cost; every file is refetchable and DB rows keep the URLs.
    const fs::path v4_stamp = root / ".cache-v4-slugdir";
    if (!fs::exists(v4_stamp, ec)) {
        std::error_code rec;
        const fs::path from = root / "img";
        if (fs::exists(from, rec)) {
            fs::rename(from, root / ".legacy-img", rec);
        }
        fs::create_directories(root / "img", rec);
        std::ofstream marker(v4_stamp, std::ios::binary);
    }

    migrate_nested_chapter_dirs(root);

    // The walk is the slow part of a large cache. Stamps above stay on the
    // caller (a later request must not race the cutover); indexing does not.
    scan_ = std::thread([this] {
        index_tree();
        scan_done_.store(true, std::memory_order_release);
    });
}



void Cache::index_tree() {
    const fs::path root(conf_.root);
    struct Seed {
        std::string path;
        std::int64_t bytes;
        fs::file_time_type mtime;
    };
    std::vector<Seed> seeds;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end{};
         !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (!name.empty() && name[0] == '.') { // stamp, .tmp, .legacy copies
            it.disable_recursion_pending();
            continue;
        }
        std::error_code fec;
        if (!it->is_regular_file(fec) || fec) {
            continue;
        }
        // ponytail: cover sidecars (<hash>.json next to covers) excluded from
        // LRU byte accounting (D3).
        if (it->path().parent_path().filename() == "cover" && it->path().extension() == ".json") {
            continue;
        }
        seeds.push_back({.path = it->path().string(),
                         .bytes = static_cast<std::int64_t>(it->file_size(fec)),
                         .mtime = it->last_write_time(fec),
                        });
    }
    std::ranges::stable_sort(seeds, [](const Seed& a, const Seed& b) { return a.mtime < b.mtime; });

    std::scoped_lock lock(mu_);
    for (Seed& s : seeds) {
        std::error_code exists_ec;
        if (entries_.contains(s.path) || !fs::exists(s.path, exists_ec)) {
            continue; // a request stored or evicted this path while the walk ran
        }
        bytes_ += s.bytes;
        entries_.emplace(std::move(s.path), Entry{.bytes = s.bytes, .tick = ++tick_});
    }
}

} // namespace cache
