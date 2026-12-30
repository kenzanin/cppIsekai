#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "core/img.hpp"

#include "core/cache/cache_internal.hpp"
#include "core/cache/slug.hpp"

namespace fs = std::filesystem;

namespace {

// Canned bodies per key; anything absent fails the fetch (hermetic offline).
struct FakeState {
    std::map<std::string, std::string> bodies;
    int calls{};
    std::string last_plugin; // request-capture seam: plugin identity at fetch time

    std::optional<std::string> get(const std::string& key, const std::string& plugin) {
        ++calls;
        last_plugin = plugin;
        const auto it = bodies.find(key);
        if (it == bodies.end()) return std::nullopt;
        return it->second;
    }
};

struct TempRoot {
    fs::path path;
    TempRoot()
        : path(fs::temp_directory_path() /
               ("cppisekai_img_test_" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        fs::create_directories(path);
    }
    ~TempRoot() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

cache::Cache fake_cache(const std::string& root, const std::shared_ptr<FakeState>& state) {
    return cache::Cache(cache::Config{root, 1 << 20},
                        [state](const std::string& k, const std::string& plugin) { return state->get(k, plugin); });
}

} // namespace

TEST_CASE("img: hotlink refresh gate admits once per plugin|slug per window") {
    std::map<std::string, long long> last;
    CHECK(hotlink_refresh_due(last, 1000, "mkissa", "abc")); // first failure admits
    CHECK_FALSE(hotlink_refresh_due(last, 2000, "mkissa", "abc")); // sibling page inside window
    CHECK_FALSE(hotlink_refresh_due(last, 1000 + 10 * 60 * 1000 - 1, "mkissa", "abc"));
    CHECK(hotlink_refresh_due(last, 1000 + 10 * 60 * 1000, "mkissa", "abc")); // window elapsed
    CHECK(hotlink_refresh_due(last, 1000, "mangatown", "abc")); // other plugin unaffected
    CHECK(hotlink_refresh_due(last, 1000, "mkissa", "other")); // other slug unaffected
}

TEST_CASE("img: page-context miss returns structured fetch error (refreshable)") {
    TempRoot root;
    auto state = std::make_shared<FakeState>(); // empty: every fetch fails
    cache::Cache images = fake_cache(root.path.string(), state);
    const cache::Cache::PageCtx pctx{.plugin = "mkissa", .slug = "abc", .chapter = 13, .page = 1,
                                     .chapter_id = "abc/chapter-13-sub"};
    const ImgReply miss = serve_cached_image(images, "https://cdn/13/1.jpg", {}, pctx);
    CHECK(miss.code == 502);
    CHECK(miss.error_code == "fetch_failed");
    CHECK(miss.error_detail.find("image fetch failed") != std::string::npos);
}

TEST_CASE("img: content-type by extension, octet-stream fallback") {
    CHECK(image_mime("a.jpg") == "image/jpeg");
    CHECK(image_mime("a.jpeg") == "image/jpeg");
    CHECK(image_mime("dir/x.png") == "image/png");
    CHECK(image_mime("a.gif") == "image/gif");
    CHECK(image_mime("a.webp") == "image/webp");
    CHECK(image_mime("a.avif") == "image/avif");
    CHECK(image_mime("a.svg") == "image/svg+xml");
    CHECK(image_mime("a.bin") == "application/octet-stream");
    CHECK(image_mime("noext") == "application/octet-stream");
}

TEST_CASE("img: miss fetches+stores+serves; second view comes from disk") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/a.jpg", "JPEGBYTES"}};
    cache::Cache cache = fake_cache(root.path.string(), state);

    const ImgReply first = serve_cached_image(cache, "http://x/a.jpg", {}, {"mangadex", "slug-x", 3, 1, ""});
    CHECK(first.code == 200);
    CHECK(first.body == "JPEGBYTES");
    CHECK(first.mime == "image/jpeg");
    REQUIRE(state->calls == 1);

    // fetcher now fails: the second view must be served from disk regardless
    state->bodies.clear();
    const ImgReply again = serve_cached_image(cache, "http://x/a.jpg", {}, {"mangadex", "slug-x", 3, 1, ""});
    CHECK(again.code == 200);
    CHECK(again.body == "JPEGBYTES");
    CHECK(again.mime == "image/jpeg");
    CHECK(state->calls == 1); // no refetch: disk, not network
}

TEST_CASE("img: offline miss returns structured error") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    cache::Cache cache = fake_cache(root.path.string(), state);

    const ImgReply miss = serve_cached_image(cache, "http://x/none.webp", {}, {"mangadex", "slug-x", 3, 1, ""});
    CHECK(miss.code == 502);
    CHECK(miss.error_code == "fetch_failed");
    CHECK(miss.body.empty());
    CHECK(state->calls == 1);
}

TEST_CASE("img: no placement context returns structured 400 and costs no fetch") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/a.jpg", "JPEGBYTES"}};
    cache::Cache cache = fake_cache(root.path.string(), state);

    // Neither a cover nor a complete page: no path to serve, none to store.
    // Regression: this used to fetch and drop the bytes at img/<sha1>.<ext>.
    const ImgReply bare = serve_cached_image(cache, "http://x/a.jpg");
    CHECK(bare.code == 400);
    CHECK(bare.error_code == "missing_context");
    CHECK(bare.body.empty());
    CHECK(state->calls == 0);

    std::size_t files = 0;
    std::error_code ec;
    for (const auto& e : fs::recursive_directory_iterator(root.path / "img", ec))
        if (!e.is_directory()) ++files;
    CHECK(files == 0); // nothing written at the pool root
}

TEST_CASE("img: page-context miss fetches and lands in the v3 tree") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/p1.jpg", "PAGEBYTES"}};
    cache::Cache cache = fake_cache(root.path.string(), state);

    // Regression (reader-page live smoke): a complete page context used to
    // 404 on miss -- the context branch returned before the fetch ran.
    const cache::Cache::PageCtx ctx{"mangadex", "slug-x", 2, 1, ""};
    const ImgReply first = serve_cached_image(cache, "http://x/p1.jpg", {}, ctx);
    CHECK(first.code == 200);
    CHECK(first.body == "PAGEBYTES");
    CHECK(state->calls == 1);

    // Stored under the context layout, not the sha fallback.
    bool v3_landed = false;
    for (const auto& e : fs::recursive_directory_iterator(root.path / "img"))
        if (!e.is_directory() &&
            e.path().string().find("manga/" + cache::slug_dir("slug-x") + "/ch002/p001.") != std::string::npos)
            v3_landed = true;
    CHECK(v3_landed);

    // Second view: context hit from disk, no refetch.
    state->bodies.clear();
    const ImgReply again = serve_cached_image(cache, "http://x/p1.jpg", {}, ctx);
    CHECK(again.code == 200);
    CHECK(again.body == "PAGEBYTES");
    CHECK(state->calls == 1);
}

TEST_CASE("img: plugin identity rides the fetch (referer plumbing)") {
    TempRoot root;
    auto state = std::make_shared<FakeState>();
    state->bodies = {{"http://x/p1.jpg", "PAGEBYTES"}};
    cache::Cache cache = fake_cache(root.path.string(), state);

    // Page-context fetch: the fetcher sees the owning plugin (referer source).
    const cache::Cache::PageCtx ctx{"mangadex", "slug-x", 2, 1, ""};
    REQUIRE(serve_cached_image(cache, "http://x/p1.jpg", {}, ctx).code == 200);
    CHECK(state->last_plugin == "mangadex");

    // A contextless request has no placement path: structured error, and the
    // fetcher is never called (the img pool has no sha fallback).
    state->bodies = {{"http://x/bare.jpg", "BYTES"}};
    const int calls = state->calls;
    const auto bare = serve_cached_image(cache, "http://x/bare.jpg");
    CHECK(bare.code == 400);
    CHECK(bare.error_code == "missing_context");
    CHECK(state->calls == calls);
    CHECK(state->last_plugin == "mangadex"); // unchanged: no fetch happened
}

TEST_CASE("img: page-url fragments split into wire url, range and referer") {
    // reimanga packed chapters: the slice never reaches the wire.
    const ImgFragments packed = img_split_fragments("http://x/pack.rpk#bytes=0-999");
    CHECK(packed.url == "http://x/pack.rpk");
    CHECK(packed.range == "0-999");
    CHECK(packed.referer.empty());

    // godacomic fallback: comick CDN wants the comic page as referer.
    const ImgFragments alt = img_split_fragments("https://cdn1.comicknew.pictures/s/0_1/en/h/0.webp#ref=https://comick.art/comic/s");
    CHECK(alt.url == "https://cdn1.comicknew.pictures/s/0_1/en/h/0.webp");
    CHECK(alt.referer == "https://comick.art/comic/s");
    CHECK(alt.range.empty());

    // Both keys, either order.
    const ImgFragments both = img_split_fragments("http://x/p.webp#ref=https://r/&bytes=5-9");
    CHECK(both.range == "5-9");
    CHECK(both.referer == "https://r/");

    // No fragment: the whole string is the wire url.
    const ImgFragments plain = img_split_fragments("http://x/p.jpg");
    CHECK(plain.url == "http://x/p.jpg");
    CHECK(plain.range.empty());
    CHECK(plain.referer.empty());

    // A fragment must not steal the extension (the cache names files by it).
    CHECK(cache::internal::ext_of("http://x/p.webp#ref=https://comick.art/comic/s") == "webp");
    CHECK(cache::internal::ext_of("http://x/p.webp#bytes=0-9") == "webp");
}

TEST_CASE("img_looks_image rejects a 2xx interstitial, accepts real bytes") {
    CHECK(img_looks_image(200, "image/jpeg"));
    CHECK(img_looks_image(200, "image/webp; qs=0.9"));
    CHECK(img_looks_image(200, "")); // unknown type is not a refusal
    CHECK_FALSE(img_looks_image(404, "image/jpeg"));
    // uploads.mangadex.org: 200 text/html bot/hotlink challenge
    CHECK_FALSE(img_looks_image(200, "text/html"));
}

TEST_CASE("img_looks_image sniffs octet-stream packed/Range bodies") {
    const std::string webp = "RIFF\x00\x00\x00\x00WEBP", png = "\x89PNG\r\n\x1a\n", jpg = "\xFF\xD8\xFF\xE0";
    CHECK(img_looks_image(206, "application/octet-stream", webp));
    CHECK(img_looks_image(206, "binary/octet-stream", png));
    CHECK(img_looks_image(200, "application/octet-stream", jpg));
    CHECK(img_looks_image(200, "application/octet-stream", "GIF89a"));
    const std::string avif("\x00\x00\x00\x18" "ftypavif", 12);
    CHECK(img_looks_image(200, "application/octet-stream", avif));
    CHECK_FALSE(img_looks_image(200, "application/octet-stream", "<html>challenge</html>"));
    CHECK_FALSE(img_looks_image(200, "application/octet-stream")); // 2-arg callers stay strict
    CHECK_FALSE(img_looks_image(200, "text/html", webp)); // a lie in the header never gets sniffed
    CHECK_FALSE(img_looks_image(404, "application/octet-stream", webp));
}
