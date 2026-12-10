#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "http/state_fields.hpp"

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
