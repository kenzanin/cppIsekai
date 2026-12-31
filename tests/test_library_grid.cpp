#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "core/library/grid_query.hpp"
#include "core/library/grid_view.hpp"

#include <string>
#include <unordered_set>
#include <vector>

namespace {

SavedManga row(std::string name, std::string plugin = "p1", int added = 1, int flags = 0,
               int dup = 0, int total = 0, int read = 0, std::int64_t last_read = 0,
               std::int64_t updated = 0, bool pinned = false, std::string syn = {},
               std::string alt = {}) {
    SavedManga m;
    m.name = std::move(name);
    m.plugin = std::move(plugin);
    m.slug = m.name;
    m.added_at = added;
    m.status_flags = flags;
    m.dup_group = dup;
    m.total_ch = total;
    m.read_ch = read;
    m.last_read_at = last_read;
    m.updated_at = updated;
    m.pinned = pinned ? 1 : 0;
    m.synopsis = std::move(syn);
    m.alt_titles = std::move(alt);
    return m;
}

const std::unordered_set<std::string> kRegistered{"p1", "p2"};

std::vector<std::string> names(const core::library::GridPage& p) {
    std::vector<std::string> out;
    for (const auto* m : p.items) {
        out.push_back(m->name);
    }
    return out;
}

core::library::GridQuery parse(const std::map<std::string, std::string>& p) {
    return core::library::parse_grid_query(p);
}

} // namespace

TEST_CASE("grid query: parse and clamp") {
    const auto q = parse({{"q", "Hero"}, {"plugin", "p2"}, {"sort", "title"}, {"dir", "desc"},
                          {"dup", "1"}, {"pin", "1"}, {"f", "new:show,done:hide,bogus:show"},
                          {"page", "3"}, {"perPage", "999"}});
    CHECK(q.q == "Hero");
    CHECK(q.plugin == "p2");
    CHECK(q.sort == "title");
    CHECK(q.effective_dir() == "desc");
    CHECK(q.dup);
    CHECK(q.pin_only);
    CHECK(q.filter_state.at("new") == "show");
    CHECK(q.filter_state.at("done") == "hide");
    CHECK(q.filter_state.find("bogus") == q.filter_state.end());
    CHECK(q.page == 3);
    CHECK(q.per_page == core::library::kMaxPerPage);

    CHECK(parse({{"sort", "nonsense"}}).sort == "read");
    CHECK(parse({}).effective_dir() == "desc");
    CHECK(parse({{"sort", "title"}}).effective_dir() == "asc");
    CHECK(parse({{"dup", "1"}}).sort == "dup");
    CHECK(parse({{"sort", "dup"}}).dup);
    CHECK(parse({{"page", "-4"}, {"perPage", "0"}}).page == 1);
    CHECK(parse({}).per_page == 30);
}

TEST_CASE("grid view: q matches name, alt titles and synopsis") {
    const std::vector<SavedManga> rows{
        row("Alpha", "p1", 1, 0, 0, 0, 0, 0, 0, false, {}, R"(["Sword King","Blade"])"),
        row("Beta", "p1", 2, 0, 0, 0, 0, 0, 0, false, "A hero rises"),
        row("Gamma", "p1", 3),
    };
    CHECK(names(core::library::filter_sort_page(rows, parse({{"q", "ALPHA"}}), kRegistered)) ==
          std::vector<std::string>{"Alpha"});
    CHECK(names(core::library::filter_sort_page(rows, parse({{"q", "sword"}}), kRegistered)) ==
          std::vector<std::string>{"Alpha"});
    CHECK(names(core::library::filter_sort_page(rows, parse({{"q", "HERO RISES"}}), kRegistered)) ==
          std::vector<std::string>{"Beta"});
    CHECK(core::library::filter_sort_page(rows, parse({{"q", "zzz"}}), kRegistered).total == 0);
}

TEST_CASE("grid view: 3-state chips and status_flags bits") {
    const std::vector<SavedManga> rows{
        row("NewOne", "p1", 1, 1 | 4),         // new + ongoing
        row("DoneOne", "p1", 2, 2 | 32),       // done + completed
        row("HiatusOne", "p1", 3, 8),          // hiatus
        row("CancelOne", "p1", 4, 16),         // canceled
        row("OrphanOne", "gone", 5, 0),        // orphan
    };
    const auto run = [&](std::string f) {
        return names(core::library::filter_sort_page(rows, parse({{"f", f}}), kRegistered));
    };
    CHECK(run("new:show") == std::vector<std::string>{"NewOne"});
    CHECK(run("new:hide") ==
          std::vector<std::string>{"OrphanOne", "CancelOne", "HiatusOne", "DoneOne"});
    CHECK(run("done:show") == std::vector<std::string>{"DoneOne"});
    CHECK(run("ongoing:show") == std::vector<std::string>{"NewOne"});
    CHECK(run("hiatus:show") == std::vector<std::string>{"HiatusOne"});
    CHECK(run("canceled:show") == std::vector<std::string>{"CancelOne"});
    CHECK(run("completed:show") == std::vector<std::string>{"DoneOne"});
    CHECK(run("orphan:show") == std::vector<std::string>{"OrphanOne"});
    CHECK(run("orphan:hide").size() == 4);
    CHECK(run("new:show,ongoing:show") == std::vector<std::string>{"NewOne"});
    CHECK(run("new:show,done:show").empty());
    CHECK(run("new:off").size() == 5);
}

TEST_CASE("grid view: sort keys and tiebreaks") {
    const std::vector<SavedManga> rows{
        row("Bravo", "p1", 10, 0, 0, 10, 2, 50, 100, true),
        row("Alpha", "p1", 20, 0, 0, 10, 9, 200, 300, false),
        row("Charlie", "p1", 30, 0, 0, 10, 0, 0, 200, false),
    };
    CHECK(names(core::library::filter_sort_page(rows, parse({{"sort", "added"}, {"dir", "asc"}}),
                                                kRegistered)) ==
          std::vector<std::string>{"Bravo", "Alpha", "Charlie"});
    CHECK(names(core::library::filter_sort_page(rows, parse({{"sort", "title"}, {"dir", "desc"}}),
                                                kRegistered)) ==
          std::vector<std::string>{"Charlie", "Bravo", "Alpha"});
    CHECK(names(core::library::filter_sort_page(rows, parse({{"sort", "progress"}}), kRegistered)) ==
          std::vector<std::string>{"Charlie", "Bravo", "Alpha"});
    CHECK(names(core::library::filter_sort_page(rows, parse({{"sort", "progress"}, {"dir", "desc"}}),
                                                kRegistered)) ==
          std::vector<std::string>{"Alpha", "Bravo", "Charlie"});
    CHECK(names(core::library::filter_sort_page(rows, parse({{"sort", "read"}}), kRegistered)) ==
          std::vector<std::string>{"Alpha", "Bravo", "Charlie"});
    CHECK(names(core::library::filter_sort_page(rows, parse({{"sort", "update"}}), kRegistered)) ==
          std::vector<std::string>{"Bravo", "Charlie", "Alpha"});
}

TEST_CASE("grid view: dup cluster, pin/plugin filters and page clamp") {
    std::vector<SavedManga> rows;
    for (int i = 1; i <= 17; ++i) {
        rows.push_back(row("M" + std::to_string(i), i == 17 ? "p2" : "p1", i, 0, i % 3, 10, i % 10,
                           i * 10, i * 5, i == 17));
    }
    const auto first = core::library::filter_sort_page(rows, parse({{"perPage", "30"}}), kRegistered);
    CHECK(first.total == 17);
    CHECK(first.pages == 1);
    CHECK(first.items.size() == 17);

    const auto p3 = core::library::filter_sort_page(rows, parse({{"perPage", "10"}, {"page", "2"}}), kRegistered);
    CHECK(p3.pages == 2);
    CHECK(p3.page == 2);
    CHECK(p3.items.size() == 7);

    const auto clamped = core::library::filter_sort_page(rows, parse({{"perPage", "10"}, {"page", "999"}}),
                                                         kRegistered);
    CHECK(clamped.page == 2);

    const auto pinned =
        core::library::filter_sort_page(rows, parse({{"pin", "1"}}), kRegistered);
    CHECK(names(pinned) == std::vector<std::string>{"M17"});
    const auto plugin =
        core::library::filter_sort_page(rows, parse({{"plugin", "p2"}}), kRegistered);
    CHECK(names(plugin) == std::vector<std::string>{"M17"});

    const auto dup = core::library::filter_sort_page(rows, parse({{"dup", "1"}}), kRegistered);
    CHECK(dup.total == 12);
    for (const auto* m : dup.items) {
        CHECK(m->dup_group > 0);
    }
    for (std::size_t i = 1; i < dup.items.size(); ++i) {
        CHECK(dup.items[i - 1]->dup_group <= dup.items[i]->dup_group);
    }
}

TEST_CASE("grid view: full-shelf aggregates") {
    const std::vector<SavedManga> rows{
        row("A", "p1", 1, 1 | 2 | 4, 1, 10, 10, 5, 5, true),
        row("B", "p1", 2, 0, 0, 0, 0, 0, 0, false),
        row("C", "gone", 3, 32, 0, 5, 0, 0, 0, false),
    };
    const auto s = core::library::shelf_stats(rows, kRegistered);
    CHECK(s.total == 3);
    CHECK(s.dup_total == 1);
    CHECK(s.pinned_total == 1);
    CHECK(s.stat_read == 1);
    CHECK(s.stat_done == 1);
    CHECK(s.stat_new == 1);
    CHECK(s.stat_ongoing == 1);
    CHECK(s.stat_complete == 1);
    CHECK(s.stat_unknown == 1);
    CHECK(s.has_dup);
    CHECK(s.has_stats);
    CHECK(s.has_orphan);
    CHECK(s.saved_by_plugin.at("p1") == 2);
    CHECK(s.saved_by_plugin.at("gone") == 1);
}
