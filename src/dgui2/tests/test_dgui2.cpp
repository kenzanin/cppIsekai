// Pure logic of the FLTK shell: grid math and the shared library model. No
// window, no daemon -- widgets.hpp's drawing needs FLTK, its math does not.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "dgui2/model.hpp"

namespace {

dgui2::LibraryItem make_item(std::string name, std::string plugin, int total, int read, int flags = 0,
                             int dup = 0, std::int64_t read_at = 0) {
    dgui2::LibraryItem it;
    it.name = std::move(name);
    it.plugin = std::move(plugin);
    it.slug = it.name;
    it.total_ch = total;
    it.read_ch = read;
    it.status_flags = flags;
    it.dup_group = dup;
    it.last_read_at = read_at;
    return it;
}

} // namespace

TEST_CASE("dgui2 grid: columns follow the available width") {
    const dgui2::GridMetrics wide = dgui2::grid_metrics(1400);
    CHECK(wide.cols == 7); // (1400 + 8) / (176 + 8)
    const dgui2::GridMetrics narrow = dgui2::grid_metrics(200);
    CHECK(narrow.cols == 1);
    CHECK(narrow.card_w >= 140); // clamped, never a degenerate card
    CHECK(narrow.cover_w >= 80);
    CHECK(narrow.card_h == narrow.cover_h + dgui2::kCardFooter);
}

TEST_CASE("dgui2 grid: rows per page is cols * 5") {
    dgui2::GridMetrics m;
    m.cols = 4;
    CHECK(dgui2::rows_per_page(m) == 20);
    m.cols = 0; // defensive: never zero rows
    CHECK(dgui2::rows_per_page(m) == 5);
}

TEST_CASE("dgui2 model: the shared dgui predicates drive the FLTK grid") {
    const std::vector<dgui2::LibraryItem> items = {
        make_item("Alpha", "mangafire", 10, 10, 2, 0, 30), // done
        make_item("Beta", "mangafire", 20, 5, 1, 7, 20),   // new + dup
        make_item("Gamma", "comick", 0, 0, 0, 0, 10),
    };

    dgui2::LibraryFilter f{};
    f.sort = dgui2::LibrarySort::Added;
    f.desc = true;
    CHECK(dgui2::matches(items[0], f)); // no filter: every row passes
    f.plugin = "comick";
    CHECK_FALSE(dgui2::matches(items[0], f));
    CHECK(dgui2::matches(items[2], f));

    dgui2::LibraryFilter done{};
    done.done = dgui2::TriFilter::Show;
    CHECK(dgui2::matches(items[0], done));
    CHECK_FALSE(dgui2::matches(items[1], done));
    done.done = dgui2::TriFilter::Hide;
    CHECK_FALSE(dgui2::matches(items[0], done));
    CHECK(dgui2::matches(items[1], done));

    // desc: a larger last_read_at sorts first; asc flips it.
    CHECK(dgui2::less(items[0], items[1], dgui2::LibrarySort::Read, true));
    CHECK_FALSE(dgui2::less(items[1], items[0], dgui2::LibrarySort::Read, true));
    CHECK(dgui2::less(items[1], items[0], dgui2::LibrarySort::Read, false));
    CHECK(dgui2::less(items[0], items[1], dgui2::LibrarySort::Title, false)); // Alpha < Beta

    const dgui2::LibrarySummary s = dgui2::summary(items);
    CHECK(s.total == 3);
    CHECK(s.done == 1); // Alpha only: flag 2; Beta is 5/20, Gamma has no total
    CHECK(s.unread == 1);
    CHECK(s.duplicates == 1);
    CHECK(s.plugins.size() == 2);
    CHECK(s.plugins[0].plugin == "mangafire"); // most titles first
    CHECK(s.plugins[0].titles == 2);

    CHECK(dgui::library_page_count(0, 20) == 1);
    CHECK(dgui::library_page_count(21, 20) == 2);
    CHECK(dgui2::progress(items[1]) == doctest::Approx(0.25));
    CHECK(dgui2::progress(items[2]) == -1.0); // unknown total
}
