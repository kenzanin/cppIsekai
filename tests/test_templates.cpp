#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <crow/json.h>
#include <crow/mustache.h>

#include "core/plugin/url_codec.hpp"

namespace {

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

void spit(const std::string& path, const std::string& data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << data;
}

// 1-based line of the first differing byte (keeps a 20KB golden failure readable).
int first_diff_line(const std::string& got, const std::string& want) {
    std::size_t at = 0;
    while (at < got.size() && at < want.size() && got[at] == want[at]) ++at;
    int line = 1;
    for (std::size_t i = 0; i < at && i < got.size(); ++i)
        if (got[i] == '\n') ++line;
    return line;
}

// Render one top-level page with a representative context and diff it against
// tests/fixtures/golden/<name>.html -- locks the partial include graph and the
// context keys each page reads. Re-lock is two-step: CPPISEKAI_UPDATE_GOLDEN=1
// rewrites + reports and FAILS until CPPISEKAI_UPDATE_GOLDEN_ACK=1 is also set.
// Alpine's <template> loops must balance: an orphan closing tag throws at
// component init and silently kills every later binding (chapters never load).
std::pair<int, int> template_tag_counts(const std::string& s) {
    int open = 0;
    int close = 0;
    for (std::size_t p = 0; (p = s.find("<template", p)) != std::string::npos; ++p) {
        ++open;
        p += 8;
    }
    for (std::size_t p = 0; (p = s.find("</template>", p)) != std::string::npos; ++p) {
        ++close;
        p += 10;
    }
    return {open, close};
}

void check_golden(const std::string& name, const crow::json::wvalue& ctx) {
    crow::mustache::set_base(CPPISEKAI_TEMPLATES_DIR);
    const std::string got = crow::mustache::load(name).render(ctx).dump();
    const auto [opens, closes] = template_tag_counts(got);
    MESSAGE(name, ": template tags ", opens, " open / ", closes, " close");
    CHECK(opens == closes);
    const std::string golden = std::string(CPPISEKAI_GOLDEN_DIR) + "/" + name + ".html";

    if (std::getenv("CPPISEKAI_UPDATE_GOLDEN") != nullptr) {
        spit(golden, got);
        MESSAGE(name, ": golden rewritten -- read `git diff tests/fixtures/golden`, then re-lock with a plain run; add CPPISEKAI_UPDATE_GOLDEN_ACK=1 to accept in the same run");
        CHECK(std::getenv("CPPISEKAI_UPDATE_GOLDEN_ACK") != nullptr); // two-step re-lock: a rewrite run stays red until acknowledged, so the escape hatch cannot flip red to green silently
        return;
    }
    const std::string want = slurp(golden);
    if (got != want)
        MESSAGE(name, ": first mismatch at line ", first_diff_line(got, want), " (got ",
                got.size(), " bytes, golden ", want.size(), ")");
    CHECK(got == want);
}

crow::json::wvalue active(const char* section) {
    crow::json::wvalue c;
    c["active_" + std::string(section)] = true;
    return c;
}

// home_context() stand-in: populated plugin rail + saved grid so grid_body's
// list, cover and no-cover branches all render (grid.mustache reuses it).
crow::json::wvalue home_ctx() {
    auto c = active("library");
    c["q"] = "";
    c["plugin"] = "";
    c["filtered"] = false;
    c["total"] = "2";
    c["saved_mode"] = true;
    c["empty_saved"] = false;
    c["saved_total_all"] = "2";
    c["grid_total"] = 2;
    c["grid_pages"] = 1;
    c["grid_page"] = 1;
    c["grid_per_page"] = 30;
    c["has_dup"] = true;
    c["has_stats"] = false;
    c["has_orphan"] = false;

    std::vector<crow::json::wvalue> plugins;
    {
        crow::json::wvalue p;
        p["name"] = "mangadex";
        p["logo"] = "mangadex";
        p["titles"] = "2";
        p["current"] = true;
        plugins.push_back(std::move(p));
        crow::json::wvalue alt;
        alt["name"] = "baka";
        alt["titles"] = "0"; // no logo -> {{#logo}} false branch
        plugins.push_back(std::move(alt));
    }
    c["plugins"] = std::move(plugins);

    std::vector<crow::json::wvalue> saved;
    {
        crow::json::wvalue row;
        row["name"] = "One Piece";
        row["slug"] = "one-piece";
        row["plugin"] = "mangadex";
        row["plugin_name"] = "MangaDex"; // registry name wins over the id for the overlay label
        row["cover"] = "http://example/cover.jpg";
        row["cover_q"] = plugin::url_encode("http://example/cover.jpg"); // grid src is server-built -> fully encoded
        row["url"] = "/view/manga/mangadex/one-piece";
        row["dup"] = 3; // library-dedup 3.1: data-dup attrs exercised in golden
        row["pinned"] = true; // library-pin: the chip section must render for exactly this row
        saved.push_back(std::move(row));
        crow::json::wvalue bare;
        bare["name"] = "No Cover";
        bare["slug"] = "no-cover";
        bare["plugin"] = "baka";
        bare["plugin_name"] = "baka"; // unknown plugin -> id fallback (home_context resolves it)
        bare["cover"] = ""; // {{#cover}} false -> placeholder div
        bare["url"] = "/view/manga/baka/no-cover";
        bare["dup"] = 0;
        saved.push_back(std::move(bare));
    }
    c["saved_list"] = std::move(saved);
    return c;
}

crow::json::wvalue reader_ctx() {
    auto c = active("library");
    c["resume_ch"] = 12;
    c["resume_page"] = 3;
    c["resume_mode"] = "paged";
    c["resume_dir"] = "rtl";
    c["resume_zoom"] = "fit-width";
    return c;
}

crow::json::wvalue logs_ctx() {
    auto c = active("logs");
    c["lines"] = std::vector<std::string>{"first log line", "second log line"};
    return c;
}

} // namespace

TEST_CASE("templates: each top-level page renders to its golden file") {
    check_golden("home.mustache", home_ctx());
    check_golden("grid.mustache", home_ctx());
    check_golden("search.mustache", active("search"));
    check_golden("reader.mustache", reader_ctx());
    check_golden("detail.mustache", active("library"));
    check_golden("about.mustache", active("about"));
    check_golden("plugins.mustache", active("plugins"));
    check_golden("settings.mustache", active("settings"));
    check_golden("logs.mustache", logs_ctx());
}

// Detail-page badge lock (status-flags-followup-cleanup): every badge is
// gated on its own status_flags bit (bit0 New, bit1 Done, bits2-5 the status
// category, bit6 Dim). The badge text is static; the gate is the bit mask.
TEST_CASE("templates: detail badges are gated on their status_flags bit") {
    crow::mustache::set_base(CPPISEKAI_TEMPLATES_DIR);
    const std::string got = crow::mustache::load("detail.mustache").render(active("library")).dump();

    const std::pair<const char*, int> text_badges[] = {{"Dim", 64}};
    for (const auto& [label, bit] : text_badges) {
        const std::string gate = "x-show=\"detail.status_flags & " + std::to_string(bit) + "\"";
        const auto at = got.find(">" + std::string(label) + "</span>");
        REQUIRE(at != std::string::npos);
        const auto start = got.rfind("<span", at);
        REQUIRE(start != std::string::npos);
        const std::string span = got.substr(start, at - start);
        CHECK(span.find(gate) != std::string::npos);
    }
    // status chips changed to icon-only badges (title tooltip names the state)
    const std::pair<const char*, int> icon_badges[] = {
        {"New", 1}, {"Done", 2}, {"Ongoing", 4}, {"Hiatus", 8}, {"Canceled", 16}, {"Completed", 32},
    };
    for (const auto& [label, bit] : icon_badges) {
        const std::string gate = "x-show=\"detail.status_flags & " + std::to_string(bit) + "\"";
        const auto at = got.find(std::string("title=\"") + label + "\"");
        REQUIRE(at != std::string::npos);
        const auto start = got.rfind("<span", at);
        REQUIRE(start != std::string::npos);
        const std::string span = got.substr(start, at - start);
        CHECK(span.find(gate) != std::string::npos);
        CHECK(got.find(">" + std::string(label) + "</span>") == std::string::npos);
    }
    // the dead progressPct/isDone reference is gone
    CHECK(got.find("progressPct") == std::string::npos);
    CHECK(got.find("isDone") == std::string::npos);
}

// Badge semantics lock (library-grid-stats): New/Done come from the stored
// status_flags bitfield (bit0=is_new, bit1=is_done), not from client-side
// arithmetic over dataset.read/total/update. A golden regen could silently
// re-derive the badge in the page; this asserts the rule, not the bytes.
TEST_CASE("templates: card badge reads stored status_flags bits") {
    crow::mustache::set_base(CPPISEKAI_TEMPLATES_DIR);
    const std::string got = crow::mustache::load("home.mustache").render(home_ctx()).dump();

    // open tag of the badge span (x-show + class), sans trailing '>'.
    auto open_tag = [&got](const char* label) {
        const auto at = got.find(std::string(">").append(label).append("</span>"));
        if (at == std::string::npos) return std::string();
        const auto start = got.rfind("<span", at);
        return start == std::string::npos ? std::string() : got.substr(start, at - start);
    };

    // Done is now an icon badge: locate it by its title tooltip.
    const auto done_at = got.find(R"(title="Done")");
    REQUIRE(done_at != std::string::npos);
    const auto done_start = got.rfind("<span", done_at);
    REQUIRE(done_start != std::string::npos);
    const std::string done = got.substr(done_start, done_at - done_start);
    CHECK(done.find("x-show") != std::string::npos); // span matched, not a degenerate
    CHECK(done.find(".done") != std::string::npos);    // gated by the stored bit1
    CHECK(got.find(">Done</span>") == std::string::npos); // no text label left
    CHECK(done.find("dataset.read") == std::string::npos);  // no client-side arithmetic
    CHECK(done.find("dataset.total") == std::string::npos);
    CHECK(done.find("dataset.update") == std::string::npos);

    // locate New badge by title tooltip (icon-only, no text label)
    const auto new_at = got.find(R"(title="New")");
    REQUIRE(new_at != std::string::npos);
    const auto new_start = got.rfind("<span", new_at);
    REQUIRE(new_start != std::string::npos);
    const std::string new_badge = got.substr(new_start, new_at - new_start);
    CHECK(new_badge.find("x-show") != std::string::npos); // span matched
    CHECK(new_badge.find(".news") != std::string::npos);   // gated by the stored bit0
    CHECK(got.find(">New</span>") == std::string::npos); // no text label left
    CHECK(new_badge.find("dataset.update") == std::string::npos);

    // the row carries the bitfield the grid reads.
    CHECK(got.find("data-status-flags=") != std::string::npos);
}


// Theme lock (ui-theme): every page head applies the stored theme before first
// paint (no dark flash), the shared header carries the toggle, and the CSS pins
// the color scheme plus explicit option colors so WebKit popups stay legible.
TEST_CASE("templates: theme head script, header toggle and option rule") {
    crow::mustache::set_base(CPPISEKAI_TEMPLATES_DIR);

    // D2: inline head script, before any paint, reading the persisted key.
    const char* pages[] = {"home.mustache", "reader.mustache", "search.mustache"};
    for (const char* name : pages) {
        const std::string got = crow::mustache::load(name).render(active("library")).dump();
        const auto head_end = got.find("</head>");
        REQUIRE(head_end != std::string::npos);
        const auto script = got.find("cppisekai-theme");
        REQUIRE(script != std::string::npos);
        CHECK(script < head_end);
        CHECK(got.find("data-theme") != std::string::npos);
    }

    // D2: toggle lives in the shared header, on every page that uses it.
    const std::string home = crow::mustache::load("home.mustache").render(home_ctx()).dump();
    CHECK(home.find(R"(id="theme-toggle")") != std::string::npos);
    CHECK(home.find(R"(aria-label="Toggle theme")") != std::string::npos);

    // The reader overlay has its own top bar, so it carries the toggle too.
    const std::string reader = crow::mustache::load("reader.mustache").render(active("library")).dump();
    CHECK(reader.find(R"(id="theme-toggle")") != std::string::npos);

    // D1: option/optgroup fallback for engines that ignore color-scheme on popups,
    // and the light remap of the zinc scale (D3).
    const std::string css = slurp(std::string(CPPISEKAI_TEMPLATES_DIR) + "/../static/input.css");
    REQUIRE(!css.empty());
    CHECK(css.find("color-scheme: dark") != std::string::npos);
    CHECK(css.find("option") != std::string::npos);
    CHECK(css.find("html[data-theme=\"light\"]") != std::string::npos);
    CHECK(css.find("--color-zinc-950") != std::string::npos);
    CHECK(css.find("--color-zinc-50") != std::string::npos);
}

// UI polish lock (ui-polish):
// 1. Grid category filter buttons exist and test status_flags category bits
// 2. Dim toggle no longer on library cards (detail page only)
// 3. Accessible names (aria-label) exist on icon-only/interactive controls
TEST_CASE("templates: ui-polish controls and aria-label presence") {
    crow::mustache::set_base(CPPISEKAI_TEMPLATES_DIR);
    const std::string home = crow::mustache::load("home.mustache").render(home_ctx()).dump();

    // Category filter buttons present in grid
    CHECK(home.find(R"(aria-label="Filter ongoing")") != std::string::npos);
    CHECK(home.find(R"(aria-label="Filter hiatus")") != std::string::npos);
    CHECK(home.find(R"(aria-label="Filter canceled")") != std::string::npos);
    CHECK(home.find(R"(aria-label="Filter completed")") != std::string::npos);

    // Dim toggle removed from library cards (detail page only); locked by its absence
    CHECK(home.find(R"(data-dim-toggle=")") == std::string::npos);
    CHECK(home.find(R"(aria-label="Toggle dim cover")") == std::string::npos);

    // Plugin filter button has accessible name
    CHECK(home.find(R"(aria-label="Filter by plugin )") != std::string::npos);

    // library-plugin-label-name 1.3: visible label + aria use the registry name, while the id
    // still drives data-plugin, the click filter and the logo url.
    CHECK(home.find(R"(aria-label="Filter by plugin MangaDex")") != std::string::npos);
    CHECK(home.find(R"(setPlugin('mangadex')") != std::string::npos);
    CHECK(home.find(R"(src="/plugin/mangadex/logo")") != std::string::npos);
    CHECK(home.find("onerror=\"this.style.display='none'\">MangaDex</button>") != std::string::npos); // escaped, not raw: the content ends in a quote
    // unknown plugin (not in the registry) falls back to the id
    CHECK(home.find(R"(aria-label="Filter by plugin baka")") != std::string::npos);

    // Grid pager buttons have aria-labels
    CHECK(home.find(R"(aria-label="Previous page")") != std::string::npos);
    CHECK(home.find(R"(aria-label="Next page")") != std::string::npos);

    const std::string detail = crow::mustache::load("detail.mustache").render(active("library")).dump();
    // Detail chapter toggles and pager have accessible names
    CHECK(detail.find(R"(aria-label="Previous chapters")") != std::string::npos);
    CHECK(detail.find(R"(aria-label="Next chapters")") != std::string::npos);
    CHECK(detail.find(R"(:aria-label="ch.done ? 'Unhide chapter' : 'Hide chapter'")") != std::string::npos);
    CHECK(detail.find(R"(:aria-label="isRead(ch) ? 'Mark chapter unread' : 'Mark chapter read'")") != std::string::npos);
    CHECK(detail.find(R"x(@click="toggleDim()")x") != std::string::npos); // state lives in Alpine, not only the global dimSet
}
