#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "core/reader/window.hpp"

namespace {

using reader::Chapter;
using reader::PagesOf;
using reader::Position;
using reader::Skipped;

std::vector<std::string> pages(const std::string& ch, int count) {
    std::vector<std::string> v;
    for (int p = 1; p <= count; ++p)
        v.push_back(ch + "/p" + std::to_string(p));
    return v;
}

// Four chapters of five pages each: enough to fill a 10-window after any
// single-chapter remainder, and to prove rerouting past a skipped chapter.
struct Book {
    std::map<std::string, std::vector<std::string>> by_id{
        {"c1", pages("c1", 5)}, {"c2", pages("c2", 5)}, {"c3", pages("c3", 5)}, {"c4", pages("c4", 5)}};
    const std::vector<Chapter> ordered{{"c1", 1}, {"c2", 2}, {"c3", 3}, {"c4", 4}};

    PagesOf of() const {
        return [this](const std::string& id) {
            const auto it = by_id.find(id);
            return it == by_id.end() ? std::vector<std::string>{} : it->second;
        };
    }
};

} // namespace

TEST_CASE("window: parts carry per-chapter placement for the prefetch worker") {
    const Book book;

    // boundary spill: one part per chapter, first_page 1-based from the top
    const auto parts = reader::window_parts(book.ordered, book.of(), Position{"c1", 5}, {});
    REQUIRE(parts.size() == 2);
    CHECK(parts[0].chapter_id == "c2");
    CHECK(parts[0].number == 2);
    CHECK(parts[0].first_page == 1);
    CHECK(parts[0].urls == std::vector<std::string>{"c2/p1", "c2/p2", "c2/p3", "c2/p4", "c2/p5"});
    CHECK(parts[1].chapter_id == "c3");
    CHECK(parts[1].first_page == 1);

    // the position chapter's part starts AFTER the current page; the limit
    // (10) cuts inside the third chapter
    const auto mid = reader::window_parts(book.ordered, book.of(), Position{"c2", 3}, {});
    REQUIRE(mid.size() == 3);
    CHECK(mid[0].chapter_id == "c2");
    CHECK(mid[0].first_page == 4);
    CHECK(mid[0].urls == std::vector<std::string>{"c2/p4", "c2/p5"});
    CHECK(mid[1].chapter_id == "c3");
    CHECK(mid[1].urls.size() == 5);
    CHECK(mid[2].chapter_id == "c4");
    CHECK(mid[2].first_page == 1);
    CHECK(mid[2].urls.size() == 3); // 2 + 5 + 3 = the 10 limit

    // position page past the end: no empty part for that chapter, the window
    // just continues with the next one
    const auto beyond = reader::window_parts(book.ordered, book.of(), Position{"c2", 99}, {});
    REQUIRE(beyond.size() == 2);
    CHECK(beyond[0].chapter_id == "c3");
}

TEST_CASE("window: parts skip empties and honor the limit across parts") {
    const Book book;

    // skipped chapter: no part at all, the window reroutes past it
    const auto skipped = reader::window_parts(book.ordered, book.of(), Position{"c1", 5}, Skipped{{"c2", true}});
    REQUIRE(skipped.size() == 2);
    CHECK(skipped[0].chapter_id == "c3");
    CHECK(skipped[1].chapter_id == "c4");

    // a limit inside the second part: c2 gives 2, the rest comes from c3
    const auto cut = reader::window_parts(book.ordered, book.of(), Position{"c2", 3}, {}, 3);
    REQUIRE(cut.size() == 2);
    CHECK(cut[0].chapter_id == "c2");
    CHECK(cut[0].first_page == 4);
    CHECK(cut[0].urls.size() == 2);
    CHECK(cut[1].chapter_id == "c3");
    CHECK(cut[1].urls.size() == 1);

    // unknown position chapter: no anchor, no parts
    CHECK(reader::window_parts(book.ordered, book.of(), Position{"nope", 1}, {}).empty());
}

TEST_CASE("window: boundary spill fills from the next chapter") {
    const Book book;

    // position c1 p5 is that chapter's last page: the whole window spills
    const auto w = reader::next_window(book.ordered, book.of(), Position{"c1", 5}, {});
    const std::vector<std::string> want{"c2/p1", "c2/p2", "c2/p3", "c2/p4", "c2/p5",
                                        "c3/p1", "c3/p2", "c3/p3", "c3/p4", "c3/p5"};
    CHECK(w == want);
}

TEST_CASE("window: no page at or before the position, mid-chapter spill included") {
    const Book book;

    const auto w = reader::next_window(book.ordered, book.of(), Position{"c2", 3}, {});
    CHECK(w.size() == 10); // c2 p4..p5, c3 p1..p5, then c4 p1..p3
    CHECK(w.front() == "c2/p4");
    CHECK(w[2] == "c3/p1");
    CHECK(w.back() == "c4/p3");
    CHECK(std::none_of(w.begin(), w.end(), [](const std::string& u) { return u.find("c1/") == 0; }));
    for (int p = 1; p <= 3; ++p) // nothing at or before the current page
        CHECK(std::find(w.begin(), w.end(), "c2/p" + std::to_string(p)) == w.end());
}

TEST_CASE("window: skipped chapter excluded, window reroutes past it") {
    const Book book;

    const auto w = reader::next_window(book.ordered, book.of(), Position{"c1", 5}, Skipped{{"c2", true}});
    const std::vector<std::string> want{"c3/p1", "c3/p2", "c3/p3", "c3/p4", "c3/p5",
                                        "c4/p1", "c4/p2", "c4/p3", "c4/p4", "c4/p5"};
    CHECK(w == want); // no c2 anywhere: nothing to fetch from a skipped chapter
}

TEST_CASE("window: a duplicate chapter number is one chapter, not two") {
    // mangafire v9792 publishes every number twice (85 rows, 59 numbers): release
    // A and B of ch5 share the number but not the page urls. Reading A's last page
    // must spill into ch6, never into B's pages.
    const std::map<std::string, std::vector<std::string>> by_id{
        {"c5a", pages("c5a", 3)}, {"c5b", pages("c5b", 3)}, {"c6", pages("c6", 5)}, {"c7", pages("c7", 5)}};
    const PagesOf of = [&](const std::string& id) {
        const auto it = by_id.find(id);
        return it == by_id.end() ? std::vector<std::string>{} : it->second;
    };
    // id order puts c5a before c5b, matching the host's (number, id) sort
    const std::vector<Chapter> dup{{{"c5a", 5}, {"c5b", 5}, {"c6", 6}, {"c7", 7}}};

    // position = release A's last page: the whole window comes from c6/c7
    const auto w = reader::next_window(dup, of, Position{"c5a", 3}, {});
    CHECK(w.front() == "c6/p1");
    CHECK(w.size() == 10);
    CHECK(std::none_of(w.begin(), w.end(), [](const std::string& u) { return u.find("c5b/") == 0; }));

    // position = release B (the id-max sibling): still anchored at number 5, and
    // A sorts before it so it is never walked -- the window starts at c6
    const auto from_b = reader::next_window(dup, of, Position{"c5b", 3}, {});
    CHECK(from_b.front() == "c6/p1");
    CHECK(std::none_of(from_b.begin(), from_b.end(), [](const std::string& u) { return u.find("c5a/") == 0; }));

    // mid-chapter position on A keeps A's own remainder, then c6 (never B); the
    // 2 + 5 budget leaves 3 slots for c7
    const auto mid = reader::window_parts(dup, of, Position{"c5a", 1}, {});
    REQUIRE(mid.size() == 3);
    CHECK(mid[0].chapter_id == "c5a");
    CHECK(mid[0].first_page == 2);
    CHECK(mid[1].chapter_id == "c6");
    CHECK(mid[2].chapter_id == "c7");
    CHECK(mid[2].urls.size() == 3);

    // a skipped anchor does not hand the number over to its sibling either
    const auto skipped_anchor = reader::next_window(dup, of, Position{"c5a", 3}, Skipped{{"c5a", true}});
    CHECK(skipped_anchor.front() == "c6/p1");
    CHECK(std::none_of(skipped_anchor.begin(), skipped_anchor.end(),
                       [](const std::string& u) { return u.find("c5b/") == 0; }));

    // all-unique numbers keep the old behaviour (the guard never fires)
    const Book unique;
    CHECK(reader::next_window(unique.ordered, unique.of(), Position{"c1", 5}, {}).front() == "c2/p1");
}

TEST_CASE("window: empty page list ends the walk; a finished chapter still advances") {
    const std::vector<Chapter> chs{{"c1", 1}, {"c2", 2}, {"c3", 3}};
    const PagesOf lib = [](const std::string& id) {
        if (id == "c1") return pages("c1", 1);
        if (id == "c3") return pages("c3", 5);
        return std::vector<std::string>{}; // c2: upstream down / empty
    };
    int calls = 0;
    const PagesOf counted = [&](const std::string& id) {
        ++calls;
        return lib(id);
    };

    // c1 is finished (1 page, position 1): advance to c2; c2 empty: stop, never
    // touching c3
    const auto w = reader::next_window(chs, counted, Position{"c1", 1}, {});
    CHECK(w.empty());
    CHECK(calls == 2);
}

TEST_CASE("window: position edge cases and the limit") {
    const Book book;
    const auto of = book.of();

    // a skipped position chapter does not anchor: the window continues later
    const auto skipped_current = reader::next_window(book.ordered, of, Position{"c1", 5}, Skipped{{"c1", true}});
    CHECK(skipped_current.front() == "c2/p1");
    CHECK(skipped_current.size() == 10);

    // unknown position chapter: no anchor, no window
    CHECK(reader::next_window(book.ordered, of, Position{"nope", 1}, {}).empty());

    // caller order is irrelevant; fractional numbers sort as numbers
    const std::vector<Chapter> messy{{"c3", 3}, {"c1", 1.5}, {"c2", 2}};
    const auto w = reader::next_window(messy, of, Position{"c2", 5}, {});
    CHECK(w.size() == 5);
    CHECK(w.front() == "c3/p1");

    // the window knob is a knob
    CHECK(reader::next_window(book.ordered, of, Position{"c1", 5}, {}, 3).size() == 3);
}
