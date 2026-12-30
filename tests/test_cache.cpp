#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "core/cache/cache.hpp"
#include "core/cache/sha1.hpp"
#include "core/cache/slug.hpp"

namespace fs = std::filesystem;

namespace {

// Canned bodies per key; anything absent fails the fetch (hermetic offline).
struct FakeState {
    std::map<std::string, std::string> bodies;
    int calls{};

    std::optional<std::string> get(const std::string& key) {
        ++calls;
        const auto it = bodies.find(key);
        if (it == bodies.end()) return std::nullopt;
        return it->second;
    }
};

std::string forty(char c) { return std::string(40, c); } // 3 x 40B > 100B cap

struct TempRoot {
    fs::path path;
    TempRoot()
        : path(fs::temp_directory_path() /
               ("cppisekai_cache_test_" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        fs::create_directories(path);
        // Tests boot pre-v4 trees: the slug-dir cutover below is stamped off.
        std::ofstream(path / ".cache-v4-slugdir", std::ios::binary);
    }
    ~TempRoot() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

bool ok(const std::optional<std::string>& p) { return p && fs::exists(*p); }

// Seed the tree by hand (boot-walk / purge fixtures bypass the cache).
void put(const fs::path& p, const std::string& body) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    REQUIRE(!ec);
    std::ofstream out(p, std::ios::binary);
    out.write(body.data(), static_cast<std::streamsize>(body.size()));
    REQUIRE(out.good());
}

// Backdate mtime so boot seeds recency deterministically.
void age(const fs::path& p, std::chrono::hours h) {
    std::error_code ec;
    fs::last_write_time(p, fs::last_write_time(p, ec) - h, ec);
    REQUIRE(!ec);
}

void wait_ready(cache::Cache& c) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!c.ready() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE(c.ready());
}

} // namespace

TEST_CASE("cache: sha1 known vectors") {
    CHECK(sha1_hex("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(sha1_hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(sha1_hex("The quick brown fox jumps over the lazy dog") ==
          "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12");
}

TEST_CASE("cache: miss fetch+store, hit serves without refetch") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/a.jpg", forty('a')}, {"http://x/p.PNG?w=100", forty('p')}};
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    const std::string rel = "mangadex/manga/slug-x/ch001/p001.jpg";
    const auto a = cache.ensure("http://x/a.jpg", "img", rel);
    REQUIRE(ok(a));
    CHECK(fs::path(*a).parent_path().filename() == "ch001");
    CHECK(fs::path(*a).filename() == "p001.jpg"); // the placement path names the file
    CHECK(fs::file_size(*a) == 40);

    const int calls = state->calls;
    CHECK(cache.ensure("http://x/a.jpg", "img", rel) == a); // same path on hit
    CHECK(state->calls == calls);                           // no refetch on hit

    // img has no sha fallback: without a placement path nothing is fetched.
    CHECK(cache.ensure("http://x/p.PNG?w=100", "img") == std::nullopt);
    CHECK(state->calls == calls);

    // the api pool keeps v1 sha naming; ext comes from the url, lowercased
    CHECK(fs::path(*cache.ensure("http://x/p.PNG?w=100", "api")).extension() == ".png");
}

TEST_CASE("cache: evict on insert follows LRU, survivors stay readable") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"a", forty('a')}, {"b", forty('b')}, {"c", forty('c')}};
    cache::Cache cache(cache::Config{root.path.string(), 100}, // tiny cap
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    const auto a = cache.ensure("a", "api");
    const auto b = cache.ensure("b", "api");
    REQUIRE(ok(a));
    REQUIRE(ok(b));

    cache.ensure("a", "api"); // touch a: b becomes LRU
    const auto c = cache.ensure("c", "api");
    REQUIRE(ok(c));

    CHECK(state->calls == 3);    // touch + insert, no extra fetches
    CHECK_FALSE(fs::exists(*b)); // LRU evicted from disk...
    CHECK(fs::exists(*a));       // ...recently-used survivor...
    const int calls = state->calls;
    CHECK(cache.ensure("a", "api") == a);
    CHECK(state->calls == calls); // ...and still a hit, not a refetch

    CHECK(ok(cache.ensure("b", "api"))); // evicted key refetches fine
}

TEST_CASE("cache: restart rescans disk, counts toward cap, keeps recency") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"a", forty('a')}, {"c", forty('c')}, {"d", forty('d')}};
    const cache::Config conf{root.path.string(), 100};
    cache::Cache first(conf, [state](const std::string& k, const std::string&) { return state->get(k); });

    const auto a = first.ensure("a", "api");
    const auto c = first.ensure("c", "api");
    REQUIRE(ok(a));
    REQUIRE(ok(c));
    // distinct mtimes so the rebuilt recency order is deterministic
    std::error_code ec;
    fs::last_write_time(*a, fs::last_write_time(*a) - std::chrono::hours(2), ec);
    REQUIRE(!ec);

    cache::Cache again(conf, [state](const std::string& k, const std::string&) { return state->get(k); });
    wait_ready(again);
    const int calls = state->calls;
    CHECK(again.ensure("a", "api") == a); // rebooted entries serve from disk
    CHECK(state->calls == calls);

    const auto d = again.ensure("d", "api"); // 120B > 100B: evict, LRU = c
    REQUIRE(ok(d));                          // (a's hit above bumped its recency)
    CHECK(state->calls == calls + 1);
    CHECK_FALSE(fs::exists(*c)); // rebuilt pool counted a+c, evicts by LRU
    CHECK(fs::exists(*a));
    CHECK(fs::exists(*d));
}

TEST_CASE("cache: background scan reports ready and preserves existing entries") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"a", forty('a')}};
    const cache::Config conf{root.path.string(), 1 << 20};
    {
        cache::Cache seed(conf, [state](const std::string& k, const std::string&) { return state->get(k); });
        REQUIRE(ok(seed.ensure("a", "api")));
    }
    cache::Cache cache(conf, [state](const std::string& k, const std::string&) { return state->get(k); });
    wait_ready(cache);
    CHECK(ok(cache.ensure("a", "api")));
}

TEST_CASE("cache: failed fetch leaves nothing behind") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    CHECK(cache.ensure("http://x/none.jpg", "img", "mangadex/manga/slug-x/ch001/p001.jpg") == std::nullopt);
    std::size_t files = 0;
    std::error_code nodir; // img pool created lazily on first store
    for (const auto& e : fs::directory_iterator(root.path / "img", nodir)) {
        static_cast<void>(e);
        ++files; // no stray .tmp / partial file from the failed insert
    }
    CHECK(files == 0);
}

TEST_CASE("cache: rel_path nests the file, peek/ensure honor it") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/a.jpg", forty('a')}};
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    const std::string rel = "mangadex/slug-x/ch003/p002.jpg";
    const auto p = cache.store("http://x/a.jpg", "img", forty('a'), rel);
    REQUIRE(ok(p));
    CHECK(*p == (root.path / "img" / rel).string()); // exact structured landing
    CHECK(cache.peek("http://x/a.jpg", "img", rel).value_or("") == forty('a'));

    const int calls = state->calls; // store never fetches
    CHECK(cache.ensure("http://x/a.jpg", "img", rel) == p); // same entry on hit
    CHECK(state->calls == calls);

    // Index is on-disk-path keyed: a second rel for the same sha refetches and
    // lands beside the first; neither copy is dropped.
    const auto q = cache.ensure("http://x/a.jpg", "img", "mangadex/slug-x/ch003/p001.jpg");
    REQUIRE(ok(q));
    CHECK(q != p);
    CHECK(state->calls == calls + 1);
    CHECK(fs::exists(*p));

}

TEST_CASE("cache: boot walk spans tree depth; trim evicts across pools by mtime") {
    TempRoot root;
    const auto deep = root.path / "img" / "mangadex" / "slug-x" / "ch001" / "p001.jpg";
    const auto flat = root.path / "img" / (sha1_hex("f") + ".png");
    put(deep, forty('d'));
    put(flat, forty('f'));
    age(deep, std::chrono::hours(2)); // oldest: nested img page
    // flat img stays newest; boot seeds recency in mtime order over the whole tree

    auto state = std::make_shared<FakeState>();
    state->bodies = {{"n", forty('n')}};
    cache::Cache cache(cache::Config{root.path.string(), 100},
                       [state](const std::string& k, const std::string&) { return state->get(k); });
    wait_ready(cache);

    const auto n = cache.ensure("n", "api"); // 160B > 100B: oldest evicted
    REQUIRE(ok(n));
    CHECK(state->calls == 1);
    CHECK_FALSE(fs::exists(deep)); // nested depth was indexed, then evicted
    CHECK(fs::exists(flat));
    CHECK(fs::exists(*n));
}

TEST_CASE("cache: slug-dir cutover -- raw-slug manga trees aside once, swept next boot") {
    const auto root = fs::temp_directory_path() /
                      ("cppisekai_v4_" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "img/md/manga/some-long-slug/ch001");
    std::ofstream(root / "img/md/manga/some-long-slug/ch001/p001.webp", std::ios::binary) << forty('a');

    cache::Cache first(cache::Config{root.string(), 1 << 20}, cache::Fetcher{});
    CHECK(fs::exists(root / ".legacy-img/md/manga/some-long-slug/ch001/p001.webp"));
    CHECK(fs::exists(root / "img")); // recreated empty, ready for hashed dirs
    CHECK(fs::exists(root / ".cache-v4-slugdir"));

    cache::Cache again(cache::Config{root.string(), 1 << 20}, cache::Fetcher{});
    CHECK_FALSE(fs::exists(root / ".legacy-img")); // prior copy swept
    std::error_code ec;
    fs::remove_all(root, ec);
}

TEST_CASE("cache: one-time purge flattens v1 pools; rollback copy swept next boot") {
    TempRoot root;
    const auto img = root.path / "img";
    put(img / (sha1_hex("u") + ".png"), forty('u')); // pure sha-flat: the v1 signature
    put(root.path / ".legacy-api-old" / "x.json", "{}"); // stale rollback, even earlier boot

    cache::Cache first(cache::Config{root.path.string(), 1 << 20}, cache::Fetcher{});
    CHECK_FALSE(fs::exists(img));                                // pool renamed away...
    CHECK(fs::exists(root.path / ".legacy-img"));                // ...under the rollback name
    CHECK(fs::exists(root.path / ".legacy-img" / (sha1_hex("u") + ".png")));
    CHECK_FALSE(fs::exists(root.path / ".legacy-api-old"));      // earlier copy swept now

    put(img / (sha1_hex("v") + ".png"), forty('v')); // flat pool refills post-purge
    cache::Cache again(cache::Config{root.path.string(), 1 << 20}, cache::Fetcher{});
    CHECK(fs::exists(img / (sha1_hex("v") + ".png")));           // purge is once: stamped
    CHECK_FALSE(fs::exists(root.path / ".legacy-img"));          // prior copy swept

    // Non-sha names are live data, not residue: untouched, stamp or not.
    TempRoot live;
    put(live.path / "img" / "custom-note.txt", "{}");
    cache::Cache third(cache::Config{live.path.string(), 1 << 20}, cache::Fetcher{});
    CHECK(fs::exists(live.path / "img" / "custom-note.txt"));
}


TEST_CASE("cache: purge_pair drops the pair's pages+cover, leaves neighbours (library-promote-on-save)") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    const cache::Cache::PageCtx pg{.plugin = "mangadex", .slug = "solo-leveling", .chapter = 1, .page = 1,
                                   .chapter_id = ""};
    const auto page = cache.img_store("http://x/p1.png", "B", {}, pg);
    const cache::Cache::CoverCtx cv{.url = "http://x/cover.png", .plugin = "mangadex", .w = 800, .h = 1200,
                                    .ratio = 0.6667, .cover = true};
    const auto cover = cache.img_store("http://x/cover.png", "F", cv, {});
    const cache::Cache::PageCtx og{.plugin = "comix", .slug = "solo-leveling", .chapter = 1, .page = 1,
                                   .chapter_id = ""};
    const auto other_plugin = cache.img_store("http://x/o.png", "C", {}, og);
    const cache::Cache::PageCtx os{.plugin = "mangadex", .slug = "other-slug", .chapter = 1, .page = 1,
                                   .chapter_id = ""};
    const auto other_slug = cache.img_store("http://x/s.png", "C", {}, os);
    REQUIRE(ok(page));
    REQUIRE(ok(cover));
    REQUIRE(ok(other_plugin));
    REQUIRE(ok(other_slug));

    const auto removed = cache.purge_pair("mangadex", "solo-leveling", {"http://x/cover.png"});
    CHECK(removed >= 2);
    CHECK_FALSE(fs::exists(*page));
    CHECK_FALSE(fs::exists(*cover));
    CHECK(fs::exists(*other_plugin)); // same slug, other plugin namespace
    CHECK(fs::exists(*other_slug));   // other slug, same plugin

    // re-add path: the pair is writable again straight after the purge
    const auto again = cache.img_store("http://x/p2.png", "C", {}, pg);
    REQUIRE(ok(again));
    CHECK(fs::path(*again).parent_path().parent_path().filename() == cache::slug_dir("solo-leveling"));
}

TEST_CASE("cache: purge_all_images drops every image, leaves non-img entries (settings clear-all)") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    const cache::Cache::PageCtx pg{.plugin = "mangadex", .slug = "one", .chapter = 1, .page = 1};
    const auto p = cache.img_store("http://x/p1.png", "B", {}, pg);
    const cache::Cache::CoverCtx cv{.url = "http://x/c.png", .plugin = "mangadex", .w = 800, .h = 1200,
                                     .ratio = 0.6667, .cover = true};
    const auto c = cache.img_store("http://x/c.png", "F", cv, {});
    REQUIRE(ok(p));
    REQUIRE(ok(c));
    // Non-image entry (api envelope) must survive.
    const auto api = cache.store("api:mangadex:search:a", "api", "{}", "api/mangadex/search/a.json");
    REQUIRE(ok(api));

    const auto removed = cache.purge_all_images();
    CHECK(removed >= 2);
    CHECK_FALSE(fs::exists(*p));
    CHECK_FALSE(fs::exists(*c));
    CHECK(fs::exists(*api));
}

// V3 (cache-layout-v3): context-aware landing paths, sidecar, extension-free lookup.
TEST_CASE("cache v3: page landing paths + duplicate chapter disambiguation") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    cache::Cache::PageCtx pg{.plugin = "mangadex", .slug = "solo-leveling",
                             .chapter = 12, .page = 3};
    const auto p = cache.img_store("http://x/p3.png", "B", {}, pg);
    REQUIRE(ok(p));
    CHECK(*p == (root.path / "img" / "mangadex" / "manga" / cache::slug_dir("solo-leveling") /
                 "ch012" / "p003.png").string());

    // zero-pad: ch 2 -> ch002
    cache::Cache::PageCtx p2 = pg;
    p2.chapter = 2; p2.page = 1;
    const auto r = cache.img_store("http://x/p1.jpg", "D", {}, p2);
    REQUIRE(ok(r));
    CHECK(fs::path(*r).parent_path().filename().string() == "ch002");

    // duplicate chapter numbers (multi-language ch076 x2): the id8 suffix
    // keeps one dir per chapter id; >8-char ids take the last 8
    cache::Cache::PageCtx p3 = pg;
    p3.chapter_id = "12345678";
    const auto d = cache.img_store("http://x/p3b.png", "F", {}, p3);
    REQUIRE(ok(d));
    CHECK(fs::path(*d).parent_path().filename().string() == "ch012-12345678");

    cache::Cache::PageCtx p4 = pg;
    p4.chapter_id = "a1b2c3d4e5f6";
    const auto e = cache.img_store("http://x/p3c.png", "G", {}, p4);
    REQUIRE(ok(e));
    CHECK(fs::path(*e).parent_path().filename().string() == "ch012-c3d4e5f6");

    // slash in the id suffix stays one flat dir (no nested path component).
    cache::Cache::PageCtx p5 = pg;
    p5.chapter = 13;
    p5.page = 1;
    p5.chapter_id = "manga/v02/c013.3";
    const auto slash = cache.img_store("http://x/p3d.png", "H", {}, p5);
    REQUIRE(ok(slash));
    CHECK(fs::path(*slash).parent_path().filename().string() == "ch013-2_c013.3");
    CHECK(fs::path(*slash).parent_path().parent_path().filename().string() == cache::slug_dir("solo-leveling"));

    // no placement context -> refused, nothing lands at the pool root (D5:
    // the img pool has no sha fallback)
    CHECK(cache.img_store("http://x/plain.gif", "E", {}, {}) == std::nullopt);
    CHECK_FALSE(fs::exists(root.path / "img" / (sha1_hex("http://x/plain.gif") + ".gif")));
}

TEST_CASE("cache boot: legacy nested chapter dirs flatten and ch000 duplicates merge") {
    TempRoot root;
    const auto base = root.path / "img" / "fanfox" / "manga" / cache::slug_dir("binbou");
    put(base / "ch013-2" / "c013.3" / "p001.webp", forty('a'));
    put(base / "ch000-2" / "c013.3" / "p002.webp", forty('b'));

    auto state = std::make_shared<FakeState>();
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    CHECK(fs::exists(base / "ch013-2_c013.3" / "p001.webp"));
    CHECK(fs::exists(base / "ch013-2_c013.3" / "p002.webp"));
    CHECK_FALSE(fs::exists(base / "ch013-2"));
    CHECK_FALSE(fs::exists(base / "ch000-2_c013.3"));
}

TEST_CASE("cache v3: cover landing + sidecar round-trip") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    cache::Cache::CoverCtx cv{.url = "http://x/cover.png", .w = 800, .h = 1200, .cover = true};
    const auto c = cache.img_store("http://x/cover.png", "F", cv, {});
    REQUIRE(ok(c));
    CHECK(fs::path(*c).parent_path().filename() == "cover");
    // ratio rides in the filename as fixed-point 4 digits: 800/1200 -> 6667
    CHECK(fs::path(*c).filename().string().find("-6667.") != std::string::npos);
    CHECK(!fs::exists(*c + ".json")); // no sidecar files anymore
    CHECK(cache::Cache::ratio_of_name(fs::path(*c).filename().string()) > 0.66);
    CHECK(cache::Cache::ratio_of_name(fs::path(*c).filename().string()) < 0.67);

    // cover without dims -> "-0" suffix, ratio parse yields 0.0 (no header)
    cache::Cache::CoverCtx nodims{.url = "http://x/c2.png", .cover = true};
    const auto c2 = cache.img_store("http://x/c2.png", "G", nodims, {});
    REQUIRE(ok(c2));
    CHECK(cache::Cache::ratio_of_name(fs::path(*c2).filename().string()) == 0.0);
}

TEST_CASE("cache v3: cover_serve is extension-free; absent -> nullopt") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/cv.jpg", forty('i')}};
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    cache::Cache::CoverCtx cv{.url = "http://x/cv.jpg", .plugin = "mangadex",
                              .w = 100, .h = 200, .cover = true};
    REQUIRE(ok(cache.img_store("http://x/cv.jpg", "H", cv, {})));
    REQUIRE(cache.cover_serve("mangadex", "http://x/cv.jpg").has_value());
    CHECK(!cache.cover_serve("mangadex", "http://x/other.jpg").has_value());
}

TEST_CASE("cache v3: stale index entry after manual wipe falls through to refetch") {
    // Feature lock (offline-first invariant): a hit must serve the DISK file.
    // When the file is deleted under a running daemon (manual cache wipe), the
    // in-memory boot-scan index still knows the path; without the fs::exists
    // guard img_ensure returned it and serve_cached_image read an empty body ->
    // 200-blank. Guarded behavior: stale entry dropped, fetch reruns, file is
    // re-stored at the same landing path. Online-only consequence: a miss now
    // reaches fetch_ -- but a PRESENT file never triggers a refetch, so a
    // fully cached library still serves offline without any network call.
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/p1.jpg", forty('a')}, {"http://x/plain.gif", forty('c')}};
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); });

    cache::Cache::PageCtx pg{.plugin = "mangadex", .slug = "solo", .chapter = 1, .page = 1};

    // --- page ctx path: delete file, request refetches and re-lands same spot
    REQUIRE(ok(cache.img_ensure("http://x/p1.jpg", {}, pg)));
    const auto first = cache.img_ensure("http://x/p1.jpg", {}, pg); // warm hit
    REQUIRE(first.has_value());
    CHECK(state->calls == 1); // present file: no refetch (offline-first lock)
    const auto landed = *first;
    fs::remove(landed);
    state->calls = 0;
    const auto again = cache.img_ensure("http://x/p1.jpg", {}, pg);
    REQUIRE(again.has_value());
    CHECK(state->calls == 1);                    // stale hit fell through to fetch
    CHECK(*again == landed);                     // re-landed at the exact v3 spot
    CHECK(fs::file_size(*again) == 40);          // body re-stored, not blank

    // --- second page slot: same guard, its own landing path
    cache::Cache::PageCtx pg2 = pg;
    pg2.chapter = 2;
    state->bodies["http://x/plain.gif"] = forty('c');
    REQUIRE(ok(cache.img_ensure("http://x/plain.gif", {}, pg2)));
    const auto fb = cache.img_ensure("http://x/plain.gif", {}, pg2);
    REQUIRE(fb.has_value());
    fs::remove(*fb);
    const auto fb2 = cache.img_ensure("http://x/plain.gif", {}, pg2);
    // stale entry dropped, refetch succeeds (body present) -> re-stored
    REQUIRE(fb2.has_value());
    CHECK(*fb2 == *fb);
    CHECK(fs::file_size(*fb2) == 40);

    // --- cover path: cover_serve hit on a deleted file refetches
    state->bodies["http://x/cv.jpg"] = forty('b');
    cache::Cache::CoverCtx cv{.url = "http://x/cv.jpg", .plugin = "mangadex",
                              .w = 100, .h = 200, .cover = true};
    REQUIRE(ok(cache.img_store("http://x/cv.jpg", "H", cv, {})));
    const auto c1 = cache.img_ensure("http://x/cv.jpg", cv, {});
    REQUIRE(c1.has_value());
    fs::remove(*c1);
    const auto c2 = cache.img_ensure("http://x/cv.jpg", cv, {});
    REQUIRE(c2.has_value());
    CHECK(*c2 == *c1);
    CHECK(fs::file_size(*c2) == 40);
}

TEST_CASE("cache: namespace resolver keys the on-disk directory, id is the fallback") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/page.jpg", forty('p')}};
    // id -> display-name namespace; an empty result means "keep the id"
    auto ns = [](const std::string& id) -> std::string {
        return id == "mangadex" ? std::string("mangadex-name") : std::string{};
    };
    cache::Cache cache(cache::Config{root.path.string(), 1 << 20},
                       [state](const std::string& k, const std::string&) { return state->get(k); }, ns);

    CHECK(cache.ns("mangadex") == "mangadex-name"); // resolver wins
    CHECK(cache.ns("other") == "other");            // empty result -> id

    cache::Cache::PageCtx pg{.plugin = "mangadex", .slug = "solo-leveling", .chapter = 3, .page = 1};
    const auto p = cache.img_ensure("http://x/page.jpg", {}, pg);
    REQUIRE(ok(p));
    CHECK(fs::path(*p).generic_string().find("img/mangadex-name/manga/" + cache::slug_dir("solo-leveling") +
                                             "/ch003/p001") !=
          std::string::npos);

    cache::Cache::PageCtx p2 = pg;
    p2.plugin = "other";
    const auto p2p = cache.img_ensure("http://x/page.jpg", {}, p2);
    REQUIRE(ok(p2p));
    CHECK(fs::path(*p2p).generic_string().find("img/other/manga/" + cache::slug_dir("solo-leveling") + "/") !=
          std::string::npos);
}

TEST_CASE("cache v3: page-image misses serialize per URL host") {
    // REQ-cache-layout-13: CF-hosted CDNs 403 concurrent GETs per host; the
    // reader fires ~10 /cache/img misses at once (each on its own Crow thread),
    // so the gate must make same-host fetch_() sections disjoint while
    // different hosts stay parallel and hits never touch the gate.
    TempRoot root;
    struct Overlap {
        std::mutex mu;
        int in_flight = 0;
        int max_seen = 0;
        int calls = 0;
        void enter() {
            const std::scoped_lock l(mu);
            max_seen = std::max(max_seen, ++in_flight);
            ++calls;
        }
        void leave() {
            const std::scoped_lock l(mu);
            --in_flight;
        }
    };
    auto tracked = [](Overlap& o, std::chrono::milliseconds dwell) {
        return [&o, dwell](const std::string&, const std::string&) -> std::optional<std::string> {
            o.enter();
            std::this_thread::sleep_for(dwell);
            o.leave();
            return forty('d');
        };
    };
    Overlap one, two; // per-host trackers: the gate is per host, so host "one"
    auto f1 = tracked(one, std::chrono::milliseconds(150));   // misses must be
    auto f2 = tracked(two, std::chrono::milliseconds(150));   // disjoint inside
    cache::Cache gated(cache::Config{root.path.string(), 1 << 20},
                       [&](const std::string& u, const std::string& p) {
                           return u.starts_with("http://one/") ? f1(u, p) : f2(u, p);
                       });
    cache::Cache::PageCtx pg{.plugin = "p", .slug = "s", .chapter = 1, .page = 1};
    cache::Cache::PageCtx pg2 = pg;
    pg2.page = 2;
    cache::Cache::PageCtx pg3 = pg;
    pg3.page = 3; // distinct page: a real miss (same page would hit x1's file)

    // Warm one URL so a later call exercises the hit path beside the gated miss.
    REQUIRE(ok(gated.img_ensure("http://one/x1.jpg", {}, pg)));
    const int warm_calls = one.calls;

    std::vector<std::thread> ts;
    ts.emplace_back([&] { CHECK(ok(gated.img_ensure("http://one/x2.jpg", {}, pg2))); });
    ts.emplace_back([&] { CHECK(ok(gated.img_ensure("http://one/x3.jpg", {}, pg3))); });
    ts.emplace_back([&] { // different host: its own gate, runs beside the pair
        cache::Cache::PageCtx other = pg;
        other.slug = "other";
        CHECK(ok(gated.img_ensure("http://two/y1.jpg", {}, other)));
    });
    ts.emplace_back([&] { // warm URL: hit path, must not wait behind the gate
        std::this_thread::sleep_for(std::chrono::milliseconds(30)); // let a miss take the gate first
        const auto hit = gated.img_ensure("http://one/x1.jpg", {}, pg);
        REQUIRE(hit.has_value());
        CHECK(*hit == *gated.img_ensure("http://one/x1.jpg", {}, pg));
    });
    for (auto& t : ts) t.join();
    CHECK(one.max_seen <= 1);           // same-host fetch sections never overlap
    CHECK(two.max_seen <= 1);
    CHECK(one.calls == warm_calls + 2); // both same-host misses really fetched
    CHECK(two.calls == 1);

    // Control: an ungated cache (covers) fans out freely on one host.
    Overlap covers;
    auto f3 = tracked(covers, std::chrono::milliseconds(300));
    cache::Cache free_for_all(cache::Config{root.path.string(), 1 << 20}, f3);
    cache::Cache::CoverCtx cv1{.url = "http://one/c1.jpg", .plugin = "p", .cover = true};
    cache::Cache::CoverCtx cv2{.url = "http://one/c2.jpg", .plugin = "p", .cover = true};
    std::thread t1([&] { CHECK(ok(free_for_all.img_ensure("http://one/c1.jpg", cv1, {}))); });
    std::thread t2([&] { CHECK(ok(free_for_all.img_ensure("http://one/c2.jpg", cv2, {}))); });
    t1.join();
    t2.join();
    CHECK(covers.max_seen == 2); // control proves the tracker would see overlap
}

TEST_CASE("cache v3: image_concurrency admits N in-flight fetches per (host, plugin)") {
    // REQ-cache-layout-14: the manifest image_concurrency sizes a per-(host,
    // plugin) counting semaphore; default 1 stays serial, distinct plugins
    // sharing a host gate independently.
    TempRoot root;
    struct Overlap {
        std::mutex mu;
        int in_flight = 0;
        int max_seen = 0;
        void enter() {
            const std::scoped_lock l(mu);
            max_seen = std::max(max_seen, ++in_flight);
        }
        void leave() {
            const std::scoped_lock l(mu);
            --in_flight;
        }
    };
    Overlap o;
    cache::Cache c(cache::Config{root.path.string(), 1 << 20}, [&](const std::string&, const std::string&) {
        o.enter();
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        o.leave();
        return forty('e');
    });
    // limit 2 for plugin "fast", serial default for "slow"
    c.set_img_limit([](const std::string& p) { return p == "fast" ? 2 : 1; });
    cache::Cache::PageCtx fast{.plugin = "fast", .slug = "s", .chapter = 1, .page = 1, .chapter_id = ""};
    cache::Cache::PageCtx fast2 = fast; fast2.page = 2;
    cache::Cache::PageCtx fast3 = fast; fast3.page = 3;
    cache::Cache::PageCtx slow{.plugin = "slow", .slug = "s", .chapter = 1, .page = 1, .chapter_id = ""};

    std::vector<std::thread> ts;
    ts.emplace_back([&] { CHECK(ok(c.img_ensure("http://h/a.jpg", {}, fast))); });
    ts.emplace_back([&] { CHECK(ok(c.img_ensure("http://h/b.jpg", {}, fast2))); });
    ts.emplace_back([&] { CHECK(ok(c.img_ensure("http://h/c.jpg", {}, fast3))); }); // third waits
    for (auto& t : ts) t.join();
    CHECK(o.max_seen == 2); // exactly the manifest limit, third really queued

    // Independent gates: a serial plugin on the same host runs beside "fast".
    Overlap slow_o;
    cache::Cache c2(cache::Config{root.path.string(), 1 << 20}, [&](const std::string&, const std::string& plugin) {
        const bool tracked = plugin == "slow";
        if (tracked) slow_o.enter();
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        if (tracked) slow_o.leave();
        return forty('f');
    });
    c2.set_img_limit([](const std::string& p) { return p == "fast" ? 2 : 1; });
    cache::Cache::PageCtx slow2 = slow;
    slow2.page = 2;
    std::thread ta([&] { CHECK(ok(c2.img_ensure("http://h/x.jpg", {}, fast))); });
    std::thread tb([&] { CHECK(ok(c2.img_ensure("http://h/y.jpg", {}, slow))); });
    std::thread tc([&] { CHECK(ok(c2.img_ensure("http://h/z.jpg", {}, slow2))); });
    ta.join();
    tb.join();
    tc.join();
    CHECK(slow_o.max_seen == 1); // per-plugin gate keeps two slow fetches serial
}

TEST_CASE("cache v3: disabled plugin serves hits, never fetches on miss") {
    TempRoot root;
    int fetches = 0;
    cache::Cache c(cache::Config{root.path.string(), 1 << 20}, [&](const std::string&, const std::string&) {
        ++fetches;
        return forty('g');
    });
    bool enabled = false;
    c.set_img_enabled([&](const std::string&) { return enabled; });
    const cache::Cache::PageCtx pg{.plugin = "off", .slug = "s", .chapter = 1, .page = 1, .chapter_id = ""};
    CHECK(!ok(c.img_ensure("http://x/g1.jpg", {}, pg)));
    CHECK(fetches == 0); // no connection for a disabled plugin
    enabled = true;
    const auto first = c.img_ensure("http://x/g1.jpg", {}, pg);
    REQUIRE(ok(first));
    CHECK(fetches == 1);
    enabled = false;
    const auto warm = c.img_ensure("http://x/g1.jpg", {}, pg);
    REQUIRE(ok(warm));
    CHECK(*warm == *first); // disk hit still serves while disabled
    CHECK(fetches == 1);
}
