#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "core/state_fields.hpp"

using http::api::chapter_cache_fields;

TEST_CASE("chapter state: a prefetched chapter reports cached without total") {
    // The regression: reading ch N's last page fills ch N+1 on disk, but N+1 was
    // never opened so it has no stored page rows. The row must still show a count.
    const auto f = chapter_cache_fields(0, 9);
    CHECK(f.cached.has_value());
    CHECK(*f.cached == 9);
    CHECK_FALSE(f.total.has_value());
}

TEST_CASE("chapter state: a known total reports both counters") {
    const auto f = chapter_cache_fields(50, 26);
    REQUIRE(f.total.has_value());
    REQUIRE(f.cached.has_value());
    CHECK(*f.total == 50);
    CHECK(*f.cached == 26);
}

TEST_CASE("chapter state: cleared directory reads zero, not absent") {
    // The dir was purged but the page list is stored: the row must show 0 so the
    // CBZ control knows the chapter is not exportable.
    const auto f = chapter_cache_fields(20, std::nullopt);
    REQUIRE(f.total.has_value());
    REQUIRE(f.cached.has_value());
    CHECK(*f.cached == 0);
}

TEST_CASE("chapter state: unknown total and no directory omits both") {
    const auto f = chapter_cache_fields(0, std::nullopt);
    CHECK_FALSE(f.total.has_value());
    CHECK_FALSE(f.cached.has_value());
}

TEST_CASE("chapter state: an empty directory on an unparsed chapter stays absent") {
    // Nothing on disk and nothing stored: the row keeps its "-" rather than
    // claiming a chapter with zero cached pages.
    const auto f = chapter_cache_fields(0, 0);
    CHECK_FALSE(f.total.has_value());
    CHECK_FALSE(f.cached.has_value());
}

// chapter_dir_suffix: the id8 cache-dir suffix must ignore a trailing '/' --
// mangacatalog ids end "chapter-1/" and page_rel wrote the dir WITHOUT it
// (the slash became a path separator), so the raw last-8 never matched and
// /chapter/state reported no cached pages for fully-read chapters (exiled).
TEST_CASE("chapter_dir_suffix: emulates page_rel id8 + fs slash collapse") {
    using http::api::chapter_dir_suffix;
    // exiled live id ends '/': page_rel wrote 'ch001-' + 'apter-1/' and the fs
    // ate the trailing slash as a separator -> dir suffix is 'apter-1' (7).
    CHECK(chapter_dir_suffix(
              "https://w5.theexiledheavyknight.com/manga/the-exiled-heavy-knight-knows-how-to-game-the-system-chapter-1/") ==
          "apter-1");
    // 1manga live id has no slash: last-8 verbatim.
    CHECK(chapter_dir_suffix("https://x/reader:chapter-1") == "hapter-1");
    CHECK(chapter_dir_suffix("https://x/reader:chapter-2.1") == "pter-2.1");
    // internal slash in the last 8 chars becomes '_' (fanfox fractional id).
    CHECK(chapter_dir_suffix("manga/v02/c013.3") == "2_c013.3");
    CHECK(chapter_dir_suffix("manga/v01/c001") == "v01_c001");
    // ids <= 8 chars: page_rel uses them whole; a trailing slash still collapses.
    CHECK(chapter_dir_suffix("ch01/") == "ch01");
    CHECK(chapter_dir_suffix("abc") == "abc");
    CHECK(chapter_dir_suffix("/") == "");
    CHECK(chapter_dir_suffix("") == "");
}
