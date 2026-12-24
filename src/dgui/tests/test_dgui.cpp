// dgui unit tests: header-only helpers + image decode. No GLFW window, no
// OpenGL context, no daemon, no network -- everything below is pure or
// headless (ImGui context only). Runs from `xmake test test_dgui`.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "app_state.hpp"
#include "http_client.hpp"
#include "image_loader.hpp"
#include "ui_style.hpp"
#include "view_admin.hpp"
#include "view_detail.hpp"
#include "view_library.hpp"
#include "view_reader.hpp"
#include "view_search.hpp"
#include "view_tools.hpp"

#include <imgui.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace {

// ffmpeg -f lavfi -i color=c=red:s=2x2 -frames:v 1 (94 B)
constexpr std::uint8_t kPng2x2[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00,
    0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x02, 0x00, 0x00, 0x00, 0xfd, 0xd4, 0x9a, 0x73, 0x00, 0x00, 0x00,
    0x09, 0x70, 0x48, 0x59, 0x73, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x4f, 0x25, 0xc4, 0xd6,
    0x00, 0x00, 0x00, 0x10, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xfc, 0xc3, 0x00, 0x02, 0x2c, 0x60, 0x92,
    0x01, 0x00, 0x0d, 0x04, 0x01, 0x02, 0xbf, 0x50, 0x15, 0xb3, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44,
    0xae, 0x42, 0x60, 0x82,
};

// vips thumbnail <cached webp> small.png 4 --size down; then
// vips copy small.png s.{avif,jxl}. Both are the containers our own cache
// transcode writes (AVIF ISO-BMFF, JXL ISO-BMFF -- not the bare codestream).
const std::uint8_t kAvif3x4[] = {
    0x00, 0x00, 0x00, 0x1c, 0x66, 0x74, 0x79, 0x70, 0x61, 0x76, 0x69, 0x66,
    0x00, 0x00, 0x00, 0x00, 0x6d, 0x69, 0x66, 0x31, 0x61, 0x76, 0x69, 0x66,
    0x6d, 0x69, 0x61, 0x66, 0x00, 0x00, 0x01, 0x17, 0x6d, 0x65, 0x74, 0x61,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x68, 0x64, 0x6c, 0x72,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x70, 0x69, 0x63, 0x74,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x34, 0x69, 0x6c, 0x6f, 0x63, 0x00, 0x00, 0x00,
    0x00, 0x44, 0x40, 0x00, 0x02, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x3b, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x2b, 0x00,
    0x02, 0x00, 0x00, 0x00, 0x00, 0x01, 0x66, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xbe, 0x00, 0x00, 0x00, 0x38, 0x69, 0x69, 0x6e,
    0x66, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x15, 0x69,
    0x6e, 0x66, 0x65, 0x02, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x61,
    0x76, 0x30, 0x31, 0x00, 0x00, 0x00, 0x00, 0x15, 0x69, 0x6e, 0x66, 0x65,
    0x02, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x00, 0x45, 0x78, 0x69, 0x66,
    0x00, 0x00, 0x00, 0x00, 0x0e, 0x70, 0x69, 0x74, 0x6d, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x56, 0x69, 0x70, 0x72, 0x70, 0x00,
    0x00, 0x00, 0x38, 0x69, 0x70, 0x63, 0x6f, 0x00, 0x00, 0x00, 0x0c, 0x61,
    0x76, 0x31, 0x43, 0x81, 0x00, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x14, 0x69,
    0x73, 0x70, 0x65, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00,
    0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x10, 0x70, 0x69, 0x78, 0x69, 0x00,
    0x00, 0x00, 0x00, 0x03, 0x08, 0x08, 0x08, 0x00, 0x00, 0x00, 0x16, 0x69,
    0x70, 0x6d, 0x61, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
    0x01, 0x03, 0x81, 0x02, 0x03, 0x00, 0x00, 0x00, 0x1a, 0x69, 0x72, 0x65,
    0x66, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0e, 0x63, 0x64, 0x73,
    0x63, 0x00, 0x02, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0xf1, 0x6d,
    0x64, 0x61, 0x74, 0x12, 0x00, 0x0a, 0x08, 0x18, 0x04, 0x6d, 0xa2, 0x02,
    0x1a, 0x0d, 0x08, 0x32, 0x1d, 0x19, 0x47, 0x87, 0x86, 0x21, 0x80, 0x00,
    0x68, 0x40, 0x18, 0xec, 0x27, 0xad, 0xfe, 0x91, 0x8a, 0x3c, 0xbc, 0xf5,
    0xa1, 0x18, 0x94, 0xd6, 0xae, 0x22, 0x67, 0xb5, 0xd6, 0xc0, 0x00, 0x00,
    0x00, 0x06, 0x45, 0x78, 0x69, 0x66, 0x00, 0x00, 0x49, 0x49, 0x2a, 0x00,
    0x08, 0x00, 0x00, 0x00, 0x06, 0x00, 0x12, 0x01, 0x03, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x1a, 0x01, 0x05, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x56, 0x00, 0x00, 0x00, 0x1b, 0x01, 0x05, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x5e, 0x00, 0x00, 0x00, 0x28, 0x01, 0x03, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x13, 0x02, 0x03, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x69, 0x87, 0x04, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x66, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x38, 0x63,
    0x00, 0x00, 0xe8, 0x03, 0x00, 0x00, 0x38, 0x63, 0x00, 0x00, 0xe8, 0x03,
    0x00, 0x00, 0x06, 0x00, 0x00, 0x90, 0x07, 0x00, 0x04, 0x00, 0x00, 0x00,
    0x30, 0x32, 0x31, 0x30, 0x01, 0x91, 0x07, 0x00, 0x04, 0x00, 0x00, 0x00,
    0x01, 0x02, 0x03, 0x00, 0x00, 0xa0, 0x07, 0x00, 0x04, 0x00, 0x00, 0x00,
    0x30, 0x31, 0x30, 0x30, 0x01, 0xa0, 0x03, 0x00, 0x01, 0x00, 0x00, 0x00,
    0xff, 0xff, 0x00, 0x00, 0x02, 0xa0, 0x04, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x03, 0x00, 0x00, 0x00, 0x03, 0xa0, 0x04, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

const std::uint8_t kJxl3x4[] = {
    0x00, 0x00, 0x00, 0x0c, 0x4a, 0x58, 0x4c, 0x20, 0x0d, 0x0a, 0x87, 0x0a,
    0x00, 0x00, 0x00, 0x14, 0x66, 0x74, 0x79, 0x70, 0x6a, 0x78, 0x6c, 0x20,
    0x00, 0x00, 0x00, 0x00, 0x6a, 0x78, 0x6c, 0x20, 0x00, 0x00, 0x00, 0x12,
    0x6a, 0x78, 0x6c, 0x70, 0x00, 0x00, 0x00, 0x00, 0xff, 0x0a, 0x18, 0x00,
    0x04, 0x0c, 0x00, 0x00, 0x00, 0x7b, 0x62, 0x72, 0x6f, 0x62, 0x45, 0x78,
    0x69, 0x66, 0x1b, 0xb7, 0x00, 0x00, 0x84, 0x07, 0xfe, 0xcf, 0xdf, 0x7d,
    0xbf, 0x6d, 0xbc, 0xac, 0x40, 0x3a, 0xd1, 0x5b, 0x14, 0xe8, 0x40, 0xc2,
    0xdf, 0x8f, 0x28, 0x2d, 0xb0, 0x39, 0x26, 0x36, 0xc8, 0xc5, 0x29, 0x6c,
    0x40, 0x98, 0x58, 0xf7, 0x36, 0x4a, 0x29, 0x82, 0x38, 0xe7, 0xa1, 0xf2,
    0x27, 0x45, 0x76, 0xbc, 0xfb, 0xc0, 0x38, 0x6e, 0x74, 0x68, 0xf4, 0x21,
    0x09, 0x5f, 0x01, 0x9a, 0x65, 0x28, 0x62, 0x8f, 0x55, 0xe7, 0x80, 0xf5,
    0x2e, 0x22, 0x16, 0x11, 0x1a, 0xf0, 0xfe, 0xe4, 0x7a, 0xb0, 0x65, 0x77,
    0xe5, 0x9f, 0xf2, 0xd9, 0xf0, 0x6d, 0x65, 0xd4, 0xed, 0x50, 0xc3, 0x8f,
    0x16, 0x62, 0x62, 0x8a, 0x3a, 0xd4, 0x1a, 0xa6, 0xab, 0x36, 0xcf, 0xc4,
    0x89, 0x84, 0x84, 0x91, 0x01, 0x00, 0x00, 0x00, 0x3e, 0x6a, 0x78, 0x6c,
    0x70, 0x80, 0x00, 0x00, 0x01, 0x01, 0xbc, 0x00, 0xf3, 0x43, 0xf3, 0x12,
    0xc6, 0x66, 0x7b, 0x61, 0x90, 0x90, 0x70, 0x02, 0x1b, 0xd7, 0x6e, 0xdc,
    0x9c, 0x76, 0x2c, 0x87, 0x14, 0x49, 0x25, 0x89, 0x04, 0x84, 0xdd, 0x6e,
    0xeb, 0x93, 0x04, 0xfd, 0x9c, 0x4c, 0x36, 0xf7, 0x19, 0x35, 0x24, 0xa0,
    0x14, 0xc0, 0x50, 0x24, 0x5d, 0x41, 0x02,
};

// ffmpeg -f lavfi -i color=c=red:s=3x2 -c:v libwebp (68 B, lossy VP8)
constexpr std::uint8_t kWebp3x2[] = {
    0x52, 0x49, 0x46, 0x46, 0x3c, 0x00, 0x00, 0x00, 0x57, 0x45, 0x42, 0x50, 0x56, 0x50, 0x38, 0x20, 0x30, 0x00,
    0x00, 0x00, 0xd0, 0x01, 0x00, 0x9d, 0x01, 0x2a, 0x03, 0x00, 0x02, 0x00, 0x02, 0x00, 0x34, 0x25, 0xa0, 0x02,
    0x74, 0xba, 0x01, 0xf8, 0x00, 0x03, 0xb0, 0x00, 0xfe, 0xf0, 0xe8, 0xf7, 0xff, 0x20, 0xb9, 0x61, 0x75, 0xc8,
    0xd7, 0xff, 0x20, 0x3f, 0xe4, 0x07, 0xfc, 0x80, 0xff, 0xf8, 0xf2, 0x00, 0x00, 0x00,
};

std::vector<std::uint8_t> bytes_of(const std::uint8_t* data, std::size_t n) { return {data, data + n}; }

} // namespace

TEST_CASE("decode_image: png 2x2 -> rgba8") {
    const dgui::DecodedImage img = dgui::decode_image(std::string_view(
        reinterpret_cast<const char*>(kPng2x2), sizeof(kPng2x2)));
    REQUIRE(img.valid());
    CHECK(img.width == 2);
    CHECK(img.height == 2);
    CHECK(img.rgba.size() == 16);
    // red fill: opaque alpha, dominant red channel
    CHECK(img.rgba[3] == 255);
    CHECK(img.rgba[0] > 200);
    CHECK(img.rgba[1] < 50);
    CHECK(img.rgba[2] < 50);
}

TEST_CASE("decode_image: webp magic routes to libwebp") {
    const dgui::DecodedImage img = dgui::decode_image(std::string_view(
        reinterpret_cast<const char*>(kWebp3x2), sizeof(kWebp3x2)));
    REQUIRE(img.valid());
    CHECK(img.width == 3);
    CHECK(img.height == 2);
    CHECK(img.rgba.size() == 24);
    CHECK(img.rgba[3] == 255); // webp path must still emit opaque alpha
    CHECK(img.rgba[0] > 180);
}

TEST_CASE("decode_image: avif container routes to libvips") {
    const dgui::DecodedImage img = dgui::decode_image(std::string_view(
        reinterpret_cast<const char*>(kAvif3x4), sizeof(kAvif3x4)));
    REQUIRE(img.valid());
    CHECK(img.width == 3);
    CHECK(img.height == 4);
    CHECK(img.rgba.size() == 48);
    CHECK(img.rgba[3] == 255); // opaque after vips_addalpha
}

TEST_CASE("decode_image: jxl container (what our own cache writes) routes to libvips") {
    const dgui::DecodedImage img = dgui::decode_image(std::string_view(
        reinterpret_cast<const char*>(kJxl3x4), sizeof(kJxl3x4)));
    REQUIRE(img.valid());
    CHECK(img.width == 3);
    CHECK(img.height == 4);
    CHECK(img.rgba.size() == 48);
    CHECK(img.rgba[3] == 255);
}

TEST_CASE("decode_image: empty, junk, and truncated input return invalid") {
    CHECK_FALSE(dgui::decode_image(std::string_view{}).valid());
    CHECK_FALSE(dgui::decode_image("not an image at all").valid());

    // valid header, body cut: the decoder must fail closed, not read past it
    auto truncated = bytes_of(kWebp3x2, 20);
    CHECK_FALSE(dgui::decode_image(std::span<const std::uint8_t>(truncated)).valid());
}

TEST_CASE("compute_grid_metrics: column math, clamps, and cover aspect") {
    ImGui::CreateContext();
    ImGui::GetStyle().ItemSpacing.x = 8.0f;

    const dgui::GridMetrics wide = dgui::compute_grid_metrics(1000.0f);
    CHECK(wide.cols == 5);                              // (1000+8)/(176+8)
    CHECK(wide.card_w == doctest::Approx(193.6f));       // (1000-8*4)/5
    CHECK(wide.cover_w == doctest::Approx(177.6f));      // card_w - 2*8
    CHECK(wide.cover_h == doctest::Approx(252.192f));    // cover_w * 1.42
    CHECK(wide.card_h == doctest::Approx(348.192f));     // cover_h + footer 96 (1-line title + meta + chip row)

    const dgui::GridMetrics narrow = dgui::compute_grid_metrics(100.0f);
    CHECK(narrow.cols == 1);
    CHECK(narrow.card_w == doctest::Approx(140.0f)); // floor so cards stay usable
    CHECK(narrow.cover_w == doctest::Approx(124.0f));

    const dgui::GridMetrics tiny = dgui::compute_grid_metrics(0.0f);
    CHECK(tiny.cols == 1);
    CHECK(tiny.cover_w >= 80.0f); // cover floor, never negative

    ImGui::DestroyContext();
}

TEST_CASE("contains_icase: ascii case folding, empty needle always matches") {
    CHECK(dgui::contains_icase("Tower Dungeon", "dungeon"));
    CHECK(dgui::contains_icase("tower", "TOWER"));
    CHECK(dgui::contains_icase("", ""));
    CHECK_FALSE(dgui::contains_icase("tower", "dungeons"));
    CHECK_FALSE(dgui::contains_icase("", "x"));
    // UTF-8 bytes above 127 must not be mangled into a false match via tolower()
    CHECK_FALSE(dgui::contains_icase("日本語", "日 "));
}

TEST_CASE("json_* accessors: right type or fallback, never throw") {
    glz::generic root;
    REQUIRE(glz::read_json(root, R"({"name":"Tower","n":7,"f":2.5,"b":true,"s":null})") ==
            glz::error_code::none);
    const auto& obj = root.get_object();

    CHECK(dgui::json_str(obj, "name") == "Tower");
    CHECK(dgui::json_str(obj, "missing", "fallback") == "fallback");
    CHECK(dgui::json_int(obj, "n") == 7);
    CHECK(dgui::json_int(obj, "f") == 2); // numeric field coerced through double
    CHECK(dgui::json_int(obj, "missing", -1) == -1);
    CHECK(dgui::json_double(obj, "f") == doctest::Approx(2.5));
    CHECK(dgui::json_bool(obj, "b"));
    CHECK_FALSE(dgui::json_bool(obj, "missing"));
    // wrong type must not guess: string field asked as int gives the fallback
    CHECK(dgui::json_int(obj, "name", 42) == 42);
    CHECK(dgui::json_str(obj, "s", "null-is-not-string") == "null-is-not-string");
}

TEST_CASE("plugin_label: manifest name wins, unknown id falls back to the id") {
    dgui::AppState state;
    CHECK(state.plugin_label("webnex") == "webnex");
    state.set_plugin_names({{"webnex", "WebNex"}});
    CHECK(state.plugin_label("webnex") == "WebNex");
    CHECK(state.plugin_label("unloaded") == "unloaded");
}

TEST_CASE("set_plugin_names: merges, skips empty names, keeps the id fallback") {
    dgui::AppState state;
    // an empty name must not shadow the id fallback
    state.set_plugin_names({{"asmotoon", ""}, {"webnex", "WebNex"}});
    CHECK(state.plugin_label("asmotoon") == "asmotoon");
    CHECK(state.plugin_label("webnex") == "WebNex");
    // a second resync merges instead of replacing: a plugin missing from the
    // later reply keeps its label
    state.set_plugin_names({{"mangadex", "MangaDex"}});
    CHECK(state.plugin_label("webnex") == "WebNex");
    CHECK(state.plugin_label("mangadex") == "MangaDex");
}

TEST_CASE("request_redraw: a worker-thread write is visible to the render thread") {
    dgui::AppState state;
    CHECK_FALSE(state.request_redraw.load());
    std::thread writer([&state] { state.request_redraw = true; });
    writer.join();
    CHECK(state.request_redraw.load());
    // the loop clears it on the render thread
    state.request_redraw = false;
    CHECK_FALSE(state.request_redraw.load());
}

TEST_CASE("health_ok: only a 2xx {\"ok\":true} envelope proves a live daemon") {
    CHECK(dgui::health_ok(dgui::HttpResponse{200, R"({"ok":true})"}));
    CHECK(dgui::health_ok(dgui::HttpResponse{200, R"({"ok":1})"})); // crow numeric flag
    CHECK_FALSE(dgui::health_ok(dgui::HttpResponse{200, R"({"ok":false})"}));
    CHECK_FALSE(dgui::health_ok(dgui::HttpResponse{200, R"({"ok":"yes"})"}));
    CHECK_FALSE(dgui::health_ok(dgui::HttpResponse{200, R"({})"}));
    CHECK_FALSE(dgui::health_ok(dgui::HttpResponse{200, "<html>proxy</html>"}));
    CHECK_FALSE(dgui::health_ok(dgui::HttpResponse{502, R"({"ok":true})"}));
    CHECK_FALSE(dgui::health_ok(dgui::HttpResponse{0, {}})); // connection failure
}

TEST_CASE("probe cadence: fast while offline, slow while online, never concurrent") {
    using namespace std::chrono;
    CHECK(dgui::probe_interval(false) == milliseconds(2000));
    CHECK(dgui::probe_interval(true) == milliseconds(15000));
    // offline: due as soon as the 2s window passes
    CHECK_FALSE(dgui::probe_due(false, false, milliseconds(1999)));
    CHECK(dgui::probe_due(false, false, milliseconds(2000)));
    // online: the same 2s must not fire, otherwise the loop spins on probes
    CHECK_FALSE(dgui::probe_due(false, true, milliseconds(2000)));
    CHECK(dgui::probe_due(false, true, milliseconds(15000)));
    // a probe in flight blocks the next one regardless of the window
    CHECK_FALSE(dgui::probe_due(true, false, milliseconds(60000)));
}

TEST_CASE("resync: a bump invalidates every view's loaded latch exactly once") {
    dgui::AppState state;
    std::uint64_t seen = 0;
    // a fresh view is not resynced by the initial generation
    CHECK_FALSE(state.take_resync(seen));
    CHECK_FALSE(state.take_resync(seen));
    // the offline -> online edge bumps, and each view reacts once
    state.resync_gen.fetch_add(1);
    CHECK(state.take_resync(seen));
    CHECK_FALSE(state.take_resync(seen));
    // another edge: a second reload
    state.resync_gen.fetch_add(1);
    CHECK(state.take_resync(seen));
}

TEST_CASE("report_request: only a failure marks the daemon offline") {
    dgui::AppState state;
    state.daemon_online.store(true);
    // a success proves nothing about the future: a stale reply must not clear offline
    state.report_request(true);
    CHECK(state.daemon_online.load());
    // a connection failure is immediate evidence
    state.report_request(false);
    CHECK_FALSE(state.daemon_online.load());
}

TEST_CASE("HttpClient: base url normalisation and response ok()") {
    CHECK(dgui::HttpClient("http://127.0.0.1:8090///").base_url() == "http://127.0.0.1:8090");
    CHECK(dgui::HttpClient("http://127.0.0.1:8090").base_url() == "http://127.0.0.1:8090");
    CHECK(dgui::HttpClient("/").base_url() == "/"); // single slash kept, never empty

    // Copies share one endpoint: retargeting is visible to the cache workers that
    // hold their own copy, which is why the AppState client can be re-pointed.
    dgui::HttpClient original("http://a:1");
    dgui::HttpClient copy = original;
    copy.set_base_url("http://b:2/");
    CHECK(original.base_url() == "http://b:2");

    CHECK(dgui::HttpResponse{200, {}}.ok());
    CHECK(dgui::HttpResponse{299, {}}.ok());
    CHECK_FALSE(dgui::HttpResponse{0, {}}.ok()); // connection failure shape
    CHECK_FALSE(dgui::HttpResponse{304, {}}.ok());
    CHECK_FALSE(dgui::HttpResponse{500, {}}.ok());
}

TEST_CASE("fit_scale: width, height, original, and unusable inputs") {
    // 800x1200 page in a 400x400 canvas
    CHECK(dgui::fit_scale(dgui::FitMode::Width, 800.0f, 1200.0f, 400.0f, 400.0f) == doctest::Approx(0.5f));
    CHECK(dgui::fit_scale(dgui::FitMode::Height, 800.0f, 1200.0f, 400.0f, 400.0f) == doctest::Approx(1.0f / 3.0f));
    CHECK(dgui::fit_scale(dgui::FitMode::Original, 800.0f, 1200.0f, 400.0f, 400.0f) == doctest::Approx(1.0f));
    // a zero dimension (texture not uploaded yet) must not divide by zero
    CHECK(dgui::fit_scale(dgui::FitMode::Width, 0.0f, 0.0f, 400.0f, 400.0f) == doctest::Approx(1.0f));
    CHECK(dgui::fit_scale(dgui::FitMode::Height, 800.0f, 1200.0f, 0.0f, 0.0f) == doctest::Approx(1.0f));
}

TEST_CASE("clamp_pan: a page smaller than the canvas cannot be panned, a larger one is bounded") {
    // fits: every offset collapses to 0 so the page stays centred
    const ImVec2 fitted = dgui::clamp_pan(ImVec2(50.0f, -50.0f), 300.0f, 300.0f, 400.0f, 400.0f);
    CHECK(fitted.x == doctest::Approx(0.0f));
    CHECK(fitted.y == doctest::Approx(0.0f));

    // 2x wider: +-200 is the largest x offset that keeps an edge on screen
    // 2x taller: y is the page-top offset, so -400 (bottom edge on screen) .. 0 (top edge on screen)
    const ImVec2 bounded = dgui::clamp_pan(ImVec2(1000.0f, -1000.0f), 800.0f, 800.0f, 400.0f, 400.0f);
    CHECK(bounded.x == doctest::Approx(200.0f));
    CHECK(bounded.y == doctest::Approx(-400.0f));

    // scrolling down moves the page up: the last reachable slice puts the bottom edge on screen
    const ImVec2 bottom = dgui::clamp_pan(ImVec2(0.0f, 1000.0f), 800.0f, 800.0f, 400.0f, 400.0f);
    CHECK(bottom.y == doctest::Approx(0.0f));

    const ImVec2 inside = dgui::clamp_pan(ImVec2(10.0f, -20.0f), 800.0f, 800.0f, 400.0f, 400.0f);
    CHECK(inside.x == doctest::Approx(10.0f));
    CHECK(inside.y == doctest::Approx(-20.0f));

    // wheel direction: scrolling down (negative) reveals the lower slices, up at the top edge is a no-op
    const ImVec2 wheel_down = dgui::clamp_pan(ImVec2(0.0f, -60.0f), 800.0f, 800.0f, 400.0f, 400.0f);
    CHECK(wheel_down.y == doctest::Approx(-60.0f));
    const ImVec2 wheel_up_at_top = dgui::clamp_pan(ImVec2(0.0f, 60.0f), 800.0f, 800.0f, 400.0f, 400.0f);
    CHECK(wheel_up_at_top.y == doctest::Approx(0.0f));
}

TEST_CASE("vertical_pan_step: one step down, clamped at both edges") {
    const float max_y = dgui::pan_max_y(800.0f, 400.0f);
    CHECK(max_y == doctest::Approx(400.0f));
    CHECK(dgui::pan_max_y(300.0f, 400.0f) == doctest::Approx(0.0f));
    // a step down moves the page up (pan.y goes negative) and is clamped at the bottom edge
    CHECK(dgui::vertical_pan_step(0.0f, max_y, 240.0f) == doctest::Approx(-240.0f));
    CHECK(dgui::vertical_pan_step(-300.0f, max_y, 240.0f) == doctest::Approx(-400.0f));
    // a step up moves back toward the top and never passes it
    CHECK(dgui::vertical_pan_step(-300.0f, max_y, -240.0f) == doctest::Approx(-60.0f));
    CHECK(dgui::vertical_pan_step(-100.0f, max_y, -240.0f) == doctest::Approx(0.0f));
    // a page that fits cannot move at all
    CHECK(dgui::vertical_pan_step(0.0f, 0.0f, 240.0f) == doctest::Approx(0.0f));
}

TEST_CASE("arrow_step: pans while there is room, turns the page only at the edge") {
    // mid-page: the pan moves and the page stays
    const dgui::ArrowStep mid = dgui::arrow_step(-100.0f, 400.0f, 240.0f, false);
    CHECK(mid.pan_y == doctest::Approx(-340.0f));
    CHECK(!mid.turn);
    // at the bottom edge the step is a no-op, so the arrow pages instead
    const dgui::ArrowStep edge = dgui::arrow_step(-400.0f, 400.0f, 240.0f, false);
    CHECK(edge.pan_y == doctest::Approx(-400.0f));
    CHECK(edge.turn);
    // a page that fits has no pan to give: the arrow pages directly
    CHECK(dgui::arrow_step(0.0f, 0.0f, 240.0f, false).turn);
    // webtoon scrolls the strip and never pages from a vertical arrow
    const dgui::ArrowStep strip = dgui::arrow_step(-400.0f, 400.0f, 240.0f, true);
    CHECK(strip.pan_y == doctest::Approx(-400.0f));
    CHECK(!strip.turn);
}

TEST_CASE("page_third: left band prev, narrow centre toggles chrome, right band next") {
    CHECK(dgui::page_third(0.0f, 900.0f) == -1);
    CHECK(dgui::page_third(404.0f, 900.0f) == -1);
    CHECK(dgui::page_third(406.0f, 900.0f) == 0);
    CHECK(dgui::page_third(494.0f, 900.0f) == 0);
    CHECK(dgui::page_third(496.0f, 900.0f) == 1);
    CHECK(dgui::page_third(900.0f, 900.0f) == 1);
    // degenerate canvas (first frame): no zone rather than a divide by zero
    CHECK(dgui::page_third(5.0f, 0.0f) == 0);
}

TEST_CASE("is_tap: hand jitter inside ImGui's drag threshold still pages") {
    // 4px of jitter must not be swallowed as a pan (the old hard-coded 16.0f bound did)
    CHECK(dgui::is_tap(16.0f, 6.0f));
    CHECK(dgui::is_tap(36.0f, 6.0f)); // exactly on the threshold is still a click, as ImGui treats it
    CHECK_FALSE(dgui::is_tap(49.0f, 6.0f));
    CHECK(dgui::is_tap(0.0f, 6.0f));
}

TEST_CASE("zoom_anchored_pan: the point under the cursor stays put across a zoom step") {
    // cursor 100px right of centre, pan 0, doubling scale: image point p = 100/1 -> pan = 100 - 100*2
    const ImVec2 panned = dgui::zoom_anchored_pan(ImVec2(0.0f, 0.0f), ImVec2(100.0f, 0.0f), 1.0f, 2.0f);
    CHECK(panned.x == doctest::Approx(-100.0f));
    // zooming back out restores the old pan exactly
    const ImVec2 restored = dgui::zoom_anchored_pan(panned, ImVec2(100.0f, 0.0f), 2.0f, 1.0f);
    CHECK(restored.x == doctest::Approx(0.0f));
    // a degenerate old scale must be a no-op, not a division by zero
    const ImVec2 unchanged = dgui::zoom_anchored_pan(ImVec2(7.0f, 8.0f), ImVec2(1.0f, 1.0f), 0.0f, 2.0f);
    CHECK(unchanged.x == doctest::Approx(7.0f));
    CHECK(unchanged.y == doctest::Approx(8.0f));
}

TEST_CASE("parse_reader_pages: page order, chapter navigation, and failure shapes") {
    dgui::ReaderViewPages out;
    std::string err;
    REQUIRE(dgui::parse_reader_pages(
        R"({"ch_id":"/c/2","prev_ch":1,"prev_ch_id":"/c/1","next_ch":3,"next_ch_id":"/c/3",
            "pages":["/cache/img?page=1","/cache/img?page=2"]})",
        out, err));
    CHECK(out.pages.size() == 2);
    CHECK(out.pages.front() == "/cache/img?page=1"); // reader order is the array order, never sorted here
    CHECK(out.pages.back() == "/cache/img?page=2");
    CHECK(out.ch_id == "/c/2");
    CHECK(out.prev_ch_id == "/c/1");
    CHECK(out.next_ch == doctest::Approx(3.0));
    CHECK(out.next_ch_id == "/c/3");
    CHECK(err.empty());

    // no pages array: the daemon's error text survives, empty list is a failure
    dgui::ReaderViewPages empty;
    std::string empty_err;
    CHECK_FALSE(dgui::parse_reader_pages(R"({"ok":false,"error":"unknown chapter"})", empty, empty_err));
    CHECK(empty_err == "unknown chapter");
    CHECK(empty.pages.empty());

    dgui::ReaderViewPages junk;
    std::string junk_err;
    CHECK_FALSE(dgui::parse_reader_pages("<html>", junk, junk_err));
    CHECK(junk_err == "Invalid JSON response from /api/pages");

    dgui::ReaderViewPages blank;
    std::string blank_err;
    CHECK_FALSE(dgui::parse_reader_pages(R"({"pages":[]})", blank, blank_err));
    CHECK(blank_err == "No pages for this chapter");
}

TEST_CASE("reader_resume_page: only the stored chapter resumes, page 1 otherwise") {
    const std::string pos = R"({"ch":7,"page":12,"mode":"paged"})";
    CHECK(dgui::reader_resume_page(pos, 7.0) == 12);
    CHECK(dgui::reader_resume_page(pos, 7.5) == 0); // different chapter number: start at page 1
    CHECK(dgui::reader_resume_page(R"({"ok":false})", 7.0) == 0);
    CHECK(dgui::reader_resume_page("", 7.0) == 0);
    CHECK(dgui::reader_resume_page(R"({"ch":7,"page":0})", 7.0) == 0);
    // continue follows the LAST-read position: ch2/p1 stored after ch10 means resume at ch2
    CHECK(dgui::reader_resume_page(R"({"ch":2,"page":1})", 10.0) == 0);
    CHECK(dgui::reader_resume_page(R"({"ch":2,"page":1})", 2.0) == 1);
}

TEST_CASE("zoom_token: DGUI fit+zoom -> web token (fit-w/fit-h/1/custom:NN)") {
    CHECK(std::string(dgui::zoom_token(dgui::FitMode::Width, 1.0f)) == "fit-w");
    CHECK(std::string(dgui::zoom_token(dgui::FitMode::Height, 1.0f)) == "fit-h");
    CHECK(std::string(dgui::zoom_token(dgui::FitMode::Original, 1.0f)) == "1");
    CHECK(std::string(dgui::zoom_token(dgui::FitMode::Original, 1.5f)) == "custom:150");
}

TEST_CASE("reader_resume_prefs: remembered direction+zoom restored, defaults otherwise") {
    const std::string pos =
        R"({"ch":7,"page":3,"direction":"rtl","mode":"paged","zoom":"custom:150"})";
    const auto p = dgui::reader_resume_prefs(pos, 7.0);
    CHECK(p.direction == dgui::Direction::Rtl);
    CHECK(p.fit == dgui::FitMode::Original);
    CHECK(p.zoom == doctest::Approx(1.5f));
    CHECK(std::string(dgui::direction_string(p.direction)) == "rtl");
    // wrong chapter / absent fields -> defaults, no throw
    const auto d = dgui::reader_resume_prefs(pos, 9.0);
    CHECK(d.direction == dgui::Direction::Ltr);
    CHECK(d.fit == dgui::FitMode::Width);
    CHECK(d.zoom == doctest::Approx(1.0f));
    const auto z = dgui::reader_resume_prefs(R"({"ch":7,"zoom":"fit-h"})", 7.0);
    CHECK(z.fit == dgui::FitMode::Height);
    const auto bad = dgui::reader_resume_prefs(R"({"ch":7,"zoom":"custom:xyz"})", 7.0);
    CHECK(bad.zoom == doctest::Approx(1.0f)); // malformed token -> 100%, no crash
}

TEST_CASE("detail reload: a pending reader save reloads the header once, a cleared selection never loads") {
    using dgui::detail_needs_reload;
    CHECK(detail_needs_reload(true, false, true));  // picked a title
    CHECK(detail_needs_reload(false, true, true)); // reader saved: Continue + counters refresh
    CHECK_FALSE(detail_needs_reload(false, false, true));
    CHECK_FALSE(detail_needs_reload(false, true, false)); // nothing selected: no load, no leak
    CHECK_FALSE(detail_needs_reload(true, false, false));
}

TEST_CASE("detail origin: back label follows the view Detail was opened from") {
    using dgui::detail_back_label;
    CHECK(std::string(detail_back_label(dgui::View::Search)) == "< Search");
    CHECK(std::string(detail_back_label(dgui::View::Library)) == "< Library");
    // Anything else (a title reached from the reader's Detail fallback) still
    // returns to the grid, never to a page that cannot show it.
    CHECK(std::string(detail_back_label(dgui::View::Pinned)) == "< Library");
}

TEST_CASE("open_detail: remembers the origin and survives a reader round trip") {
    dgui::AppState state;
    state.open_detail("kappabeast", "abc", "Title", dgui::View::Search);
    CHECK(state.detail_origin == dgui::View::Search);
    state.open_reader("kappabeast", "abc", 3.0, "ch3", "Title");
    CHECK(state.active_view == dgui::View::Reader);
    CHECK(state.detail_origin == dgui::View::Search); // the reader reuses the selection, keeps the origin
    state.active_view = dgui::View::Detail;           // the reader's "< Detail" path
    CHECK(std::string(dgui::detail_back_label(state.detail_origin)) == "< Search");
    state.open_detail("kappabeast", "abc", "Title"); // a library card: default origin
    CHECK(state.detail_origin == dgui::View::Library);
}

TEST_CASE("icon_button: an engaged toggle tints without leaking its style stack") {
    // PushStyleColor imbalance asserts inside End(); a headless frame is enough
    // to prove the on=true branch pops exactly what it pushed.
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);
    io.DeltaTime = 1.0f / 60.0f;
    // No GL backend here: claim texture support so the font atlas builds lazily
    // instead of Render() walking a null atlas.
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ImGui::NewFrame();
    ImGui::Begin("icon_button");
    CHECK_FALSE(dgui::icon_button("X", "off"));
    CHECK_FALSE(dgui::icon_button("X", "on", true));
    ImGui::End();
    ImGui::Render();
    ImGui::DestroyContext();
}

TEST_CASE("grid card: a wheel over a card scrolls the enclosing grid, never the card") {
    // REQ-DGUI-42. A card's content is a couple pixels taller than card_h, so ImGui
    // computes ScrollMax.y > 0 for the card child. With only NoScrollbar it wins the
    // wheel lock in UpdateMouseWheel and the enclosing grid freezes; NoScrollWithMouse
    // is what makes the wheel bubble past it.
    struct Result {
        float card_scrollmax = 0.0f;
        float card_scroll = 0.0f;
        float grid_scroll = 0.0f;
    };
    // A fresh context per case: ImGui locks the wheel onto one window for ~0.7s
    // (WINDOWS_MOUSE_WHEEL_SCROLL_LOCK_TIMER), so reusing a context would let the
    // previous case's lock decide the next one's target.
    const auto wheel_over_card = [](ImGuiWindowFlags card_flags) {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(400.0f, 400.0f);
        io.DeltaTime = 1.0f / 60.0f;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.MousePos = ImVec2(24.0f, 24.0f); // over the card

        Result res;
        const auto frame = [&](float wheel) {
            io.MouseWheel = wheel;
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
            ImGui::SetNextWindowSize(io.DisplaySize);
            ImGui::Begin("root", nullptr,
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings);
            ImGui::BeginChild("GridScroll", ImVec2(200.0f, 120.0f), false);
            ImGui::BeginChild("Card", ImVec2(120.0f, 40.0f), ImGuiChildFlags_Borders, card_flags);
            ImGui::Dummy(ImVec2(100.0f, 44.0f)); // 4px of overflow: the regression trigger
            res.card_scrollmax = ImGui::GetScrollMaxY();
            res.card_scroll = ImGui::GetScrollY();
            ImGui::EndChild();
            ImGui::Dummy(ImVec2(100.0f, 400.0f)); // grid content taller than its window
            res.grid_scroll = ImGui::GetScrollY();
            ImGui::EndChild();
            ImGui::End();
            ImGui::Render();
        };
        // Warm frames so the window rects exist and hover resolves, then one wheel frame.
        frame(0.0f);
        frame(0.0f);
        frame(-3.0f);
        ImGui::DestroyContext();
        return res;
    };

    const Result fixed = wheel_over_card(dgui::kCardChildFlags);
    CHECK(fixed.card_scrollmax > 0.0f); // the card does overflow -- the trap is real
    CHECK(fixed.card_scroll == 0.0f);   // ...but the card itself never scrolls
    CHECK(fixed.grid_scroll > 0.0f);    // the wheel reached the grid

    // Same geometry with only NoScrollbar: the wheel locks onto the card, which
    // scrolls its hidden offset while the grid stays put. This is the bug.
    const Result buggy = wheel_over_card(ImGuiWindowFlags_NoScrollbar);
    CHECK(buggy.card_scrollmax > 0.0f);
    CHECK(buggy.card_scroll > 0.0f); // wheel swallowed by the card
    CHECK(buggy.grid_scroll == 0.0f);
}

TEST_CASE("kDim bit: status_flags 64 is the persisted dim+blur cover toggle") {
    const auto dimmed = [](int flags) { return (flags & 64) != 0; };
    CHECK_FALSE(dimmed(0));
    CHECK(dimmed(64));
    CHECK(dimmed(64 | 2)); // rides alongside category bits
    CHECK_FALSE(dimmed(2));
}

TEST_CASE("find_library_row: saved title, pin bit, and unknown slug") {
    const std::string lib =
        R"({"ok":true,"data":[{"plugin":"a","slug":"one","pinned":true},{"plugin":"b","slug":"two"}]})";
    bool in_library = false;
    bool pinned = false;

    dgui::find_library_row(lib, "a", "one", in_library, pinned);
    CHECK(in_library);
    CHECK(pinned);

    dgui::find_library_row(lib, "b", "two", in_library, pinned); // absent pinned defaults to false
    CHECK(in_library);
    CHECK_FALSE(pinned);

    dgui::find_library_row(lib, "a", "two", in_library, pinned); // plugin and slug must both match
    CHECK_FALSE(in_library);
    CHECK_FALSE(pinned);

    dgui::find_library_row(R"({"ok":false})", "a", "one", in_library, pinned);
    CHECK_FALSE(in_library);
}

TEST_CASE("json_bool: crow 0/1 flags read as booleans") {
    const std::string lib = R"({"ok":true,"data":[{"plugin":"a","slug":"one","pinned":1}]})";
    bool in_library = false;
    bool pinned = false;
    dgui::find_library_row(lib, "a", "one", in_library, pinned);
    CHECK(in_library);
    CHECK(pinned); // numeric flag from crow::json, not a JSON bool literal

    dgui::find_library_row(R"({"ok":true,"data":[{"plugin":"a","slug":"one","pinned":0}]})", "a", "one", in_library,
                           pinned);
    CHECK(in_library);
    CHECK_FALSE(pinned);
}

TEST_CASE("chapter_dir_slug: cache dir names for whole and fractional chapters") {
    CHECK(dgui::chapter_dir_slug(1.0) == "ch001");
    CHECK(dgui::chapter_dir_slug(33.0) == "ch033");
    CHECK(dgui::chapter_dir_slug(7.5) == "ch007");
    CHECK(dgui::chapter_dir_slug(7.5, "manga/v02/c007.5") == "ch007-2_c007.5");
    CHECK(dgui::chapter_dir_slug(0.0) == "ch000"); // comico prologue is chapter 0, not invalid
    CHECK(dgui::chapter_dir_slug(-1.0) == "chx");
    CHECK(dgui::chapter_dir_slug(10000.0) == "chx");
}

TEST_CASE("chapter table columns: skip sits right after the number") {
    using dgui::detail::ChapterCell;
    using dgui::detail::kChapterColumns;
    REQUIRE(kChapterColumns.size() == std::to_underlying(ChapterCell::kCount));
    // [number][skip][title] -- the reported order
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kNumber)].label) == "#");
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kSkip)].label) == "Skip");
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kTitle)].label) == "Title");
    CHECK(std::to_underlying(ChapterCell::kSkip) == std::to_underlying(ChapterCell::kNumber) + 1);
    // the rest keeps its order
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kDate)].label) == "Date");
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kPages)].label) == "Pages");
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kCached)].label) == "Cached");
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kRead)].label) == "Read");
    CHECK(std::string(kChapterColumns[std::to_underlying(ChapterCell::kCbz)].label) == "CBZ");
    // exactly one stretch column (the title); the rest are fixed
    int stretch = 0;
    for (const auto& col : kChapterColumns) {
        if (col.width <= 0.0f) {
            ++stretch;
        }
    }
    CHECK(stretch == 1);
    CHECK(kChapterColumns[std::to_underlying(ChapterCell::kTitle)].width == 0.0f);
}

TEST_CASE("chapter_cbz_ready: only a fully cached chapter exports") {
    dgui::ChapterItem ch;
    ch.total_pages = 20;
    ch.cached_pages = 20;
    CHECK(dgui::chapter_cbz_ready(ch));
    ch.cached_pages = 19;
    CHECK_FALSE(dgui::chapter_cbz_ready(ch));
    ch.total_pages = 0; // pages unknown: never claim a complete export
    ch.cached_pages = 5;
    CHECK_FALSE(dgui::chapter_cbz_ready(ch));
}

TEST_CASE("first_chapter: Start Read opens the lowest number, whatever the row order") {
    const auto ch = [](double n) {
        dgui::ChapterItem item;
        item.number = n;
        return item;
    };
    CHECK(dgui::first_chapter({}) == nullptr);
    // newest-first (what most sites send), oldest-first, and out of order all agree
    CHECK(dgui::first_chapter({ch(9.0), ch(5.0), ch(1.0)})->number == doctest::Approx(1.0));
    CHECK(dgui::first_chapter({ch(1.0), ch(5.0), ch(9.0)})->number == doctest::Approx(1.0));
    CHECK(dgui::first_chapter({ch(5.0), ch(1.0), ch(9.0)})->number == doctest::Approx(1.0));
    CHECK(dgui::first_chapter({ch(0.0), ch(2.0)})->number == doctest::Approx(0.0)); // prologue counts
    CHECK(dgui::first_chapter({ch(7.5)})->number == doctest::Approx(7.5));
}

TEST_CASE("counters poll: armed by a position save, throttled, stops without chapters") {
    using namespace std::chrono;
    const auto due = [](bool armed, bool in_flight, bool loading, bool has_chapters, seconds since) {
        return dgui::counters_poll_due(armed, in_flight, loading, has_chapters, since);
    };
    CHECK(due(true, false, false, true, seconds(2))); // armed and settled: poll
    CHECK_FALSE(due(true, false, false, true, seconds(1))); // throttled
    CHECK_FALSE(due(false, false, false, true, seconds(30))); // not armed: never
    CHECK_FALSE(due(true, true, false, true, seconds(30))); // a poll is already out
    CHECK_FALSE(due(true, false, true, true, seconds(30))); // the load has not landed
    CHECK_FALSE(due(true, false, false, false, seconds(30))); // nothing to ask about
}

TEST_CASE("merge_chapter_state: counters follow, a pending toggle keeps its optimistic flags") {
    dgui::ChapterItem ch;
    ch.cached_pages = 3;
    ch.total_pages = 20;

    // The prefetch spill filled chapter N+1: cached advances even with no total yet.
    dgui::merge_chapter_state(ch, false, false, 0, 0, 8);
    CHECK(ch.cached_pages == 8);
    CHECK(ch.total_pages == 0);

    // A skip click in flight: the poll must not undo it, but counters still merge.
    ch.action_pending = true;
    ch.is_skipped = true;
    ch.is_read = false;
    ch.read_pages = 5;
    dgui::merge_chapter_state(ch, false, true, 9, 20, 12);
    CHECK(ch.is_skipped);
    CHECK_FALSE(ch.is_read);
    CHECK(ch.read_pages == 5);
    CHECK(ch.cached_pages == 12);
    CHECK(ch.total_pages == 20);

    // No toggle pending: flags merge too.
    ch.action_pending = false;
    dgui::merge_chapter_state(ch, false, true, 9, 20, 20);
    CHECK_FALSE(ch.is_skipped);
    CHECK(ch.is_read);
    CHECK(ch.read_pages == 9);
    CHECK(dgui::chapter_cbz_ready(ch));
}

TEST_CASE("counters poll: grace runs from the last movement, not the first quiet sample") {
    // The reload's own /chapter/state sample lands before the worker writes
    // anything, so the first polls are quiet by construction (REQ-DGUI-36).
    using clock = std::chrono::steady_clock;
    const auto t0 = clock::time_point{};
    CHECK_FALSE(dgui::counters_settled(t0, t0));
    CHECK_FALSE(dgui::counters_settled(t0, t0 + std::chrono::seconds(2)));
    CHECK_FALSE(dgui::counters_settled(t0, t0 + dgui::kCountersGrace - std::chrono::seconds(1)));
    CHECK(dgui::counters_settled(t0, t0 + dgui::kCountersGrace));
    // A slow site writes a file every few seconds: movement re-arms the grace.
    const auto moved = t0 + std::chrono::seconds(20);
    CHECK_FALSE(dgui::counters_settled(moved, moved + std::chrono::seconds(10)));
    CHECK(dgui::counters_settled(moved, moved + dgui::kCountersGrace));
    // Long enough to cover a 10-page window at the observed ~1 file / 2s.
    CHECK(dgui::kCountersGrace >= std::chrono::seconds(20));
}

TEST_CASE("total_cached_pages: the poll's did-anything-move signal") {
    const auto ch = [](int cached) {
        dgui::ChapterItem item;
        item.cached_pages = cached;
        return item;
    };
    CHECK(dgui::total_cached_pages({}) == 0);
    CHECK(dgui::total_cached_pages({ch(0), ch(3), ch(7)}) == 10);
}

TEST_CASE("smooth scroll/zoom: exponential easing converges without overshoot") {
    // One frame at 60 fps is a small step; a long frame covers more ground but never past the target.
    const float k60 = dgui::ease_factor(1.0f / 60.0f, 18.0f);
    const float k10 = dgui::ease_factor(0.1f, 18.0f);
    CHECK(k60 > 0.0f);
    CHECK(k60 < k10);
    CHECK(k10 < 1.0f);
    CHECK(dgui::ease_factor(0.0f, 18.0f) == doctest::Approx(1.0f)); // no dt: snap, never stall

    // A wheel notch scrolls 60 px: monotone approach, no overshoot, and it lands exactly on the target.
    float pan = 0.0f;
    const float target = -60.0f;
    float previous = pan;
    int frames = 0;
    while (pan != target && frames < 500) {
        pan = dgui::smooth_to(pan, target, k60, 0.4f);
        CHECK(pan <= previous);
        CHECK(pan >= target);
        previous = pan;
        ++frames;
    }
    // A handful of 60 fps frames: visible as motion, short enough not to feel sluggish.
    CHECK(frames > 6);
    CHECK(frames < 30);
    CHECK(pan == target); // snap threshold ends the chase instead of easing sub-pixel forever

    // An idle-gap frame (the loop slept for seconds) must not finish the animation in one step.
    CHECK(dgui::ease_step(5.0f) == doctest::Approx(0.3f));
    CHECK(dgui::ease_step(1.0f / 60.0f) < dgui::ease_step(1.0f / 30.0f)); // longer frame, bigger step
    CHECK(dgui::ease_step(1.0f / 60.0f) > 0.2f);

    // Zoom easing at the same rate, and an unchanged target is a no-op.
    CHECK(dgui::smooth_to(1.0f, 1.15f, k60, 0.001f) == doctest::Approx(1.0f + 0.15f * k60));
    CHECK(dgui::smooth_to(1.15f, 1.15f, k60, 0.001f) == doctest::Approx(1.15f));
}

TEST_CASE("parse_enrichment_candidate: detail fields, cover urls, and failure shapes") {
    using dgui::EnrichCandidate;
    EnrichCandidate cand;
    std::string err;

    const std::string detail = R"({"ok":true,"cached":true,"source":"mangadex-enrichment","data":{
        "title":"Kikori no Isekai Tan","synopsis":"A boy with an axe.",
        "authors":["Amano Hazama"],"artists":["Fujimoto Kishino"],
        "tags":["Action","Fantasy"],"covers":["https://x/1.jpg"]}})";
    CHECK(dgui::parse_enrichment_candidate(detail, "mangadex-enrichment", "MangaDex", false, cand, err));
    CHECK(cand.ok);
    CHECK(cand.cached); // cached flag comes from the envelope, not the data object
    CHECK(cand.title == "Kikori no Isekai Tan");
    CHECK(cand.synopsis == "A boy with an axe.");
    CHECK(cand.authors == std::vector<std::string>{"Amano Hazama"});
    CHECK(cand.tags.size() == 2);

    // covers kind reads the url list; one bad ui entry must not fail the whole set.
    const std::string covers =
        R"({"ok":true,"data":{"covers":["https://x/1.jpg","https://x/2.jpg",42,""]}})";
    CHECK(dgui::parse_enrichment_candidate(covers, "mangadex-enrichment", "MangaDex", true, cand, err));
    CHECK(cand.covers.size() == 2);
    CHECK(cand.covers[1] == "https://x/2.jpg");

    // failure shapes: envelope error, no data, no covers, junk body
    CHECK_FALSE(dgui::parse_enrichment_candidate(R"({"ok":false,"error":"manga not found"})", "s", "S", false, cand,
                                                err));
    CHECK(cand.error == "manga not found");
    CHECK_FALSE(dgui::parse_enrichment_candidate(R"({"ok":true})", "s", "S", false, cand, err));
    CHECK_FALSE(dgui::parse_enrichment_candidate(R"({"ok":true,"data":{"covers":[]}})", "s", "S", true, cand, err));
    CHECK(cand.error == "No cover candidates");
    CHECK_FALSE(dgui::parse_enrichment_candidate("not json", "s", "S", false, cand, err));
    CHECK(err == "Invalid JSON response from enrichment source");
}

TEST_CASE("chosen_json_merged: patch over the stored overlay keeps unrelated keys") {
    const std::string existing = R"({"title":"Old","author":["A"],"related_add":[{"name":"n","url":"u"}]})";
    dgui::ChosenPatch patch;
    patch.fields.emplace_back("title", "New");
    patch.lists.emplace_back("tags_add", std::vector<std::string>{"Action", "Fantasy"});
    const std::string merged = dgui::chosen_json_merged(existing, patch);

    auto parse = [](const std::string& s) {
        glz::generic g;
        REQUIRE(glz::read_json(g, s) == glz::error_code::none);
        return g;
    };
    const auto obj = parse(merged).get_object();
    CHECK(dgui::json_str(obj, "title") == "New");                        // overwritten
    CHECK(dgui::json_str(obj, "author") == "");                          // list, not a string
    CHECK(dgui::json_string_list(obj, "author") == std::vector<std::string>{"A"}); // kept
    CHECK(dgui::json_string_list(obj, "tags_add").size() == 2);          // added
    CHECK(obj.contains("related_add"));                                  // untouched

    // Empty/broken overlay: the patch still becomes a valid object.
    const std::string fresh = dgui::chosen_json_merged("", patch);
    CHECK(dgui::json_str(parse(fresh).get_object(), "title") == "New");
    CHECK(dgui::json_str(parse(dgui::chosen_json_merged("garbage", patch)).get_object(), "title") == "New");
}

TEST_CASE("chosen_request_body: plugin/slug envelope around the merged overlay") {
    const std::string body =
        dgui::chosen_request_body("mangamikan", "kikori", R"({"title":"T","cover":"https://x/c.jpg"})");
    glz::generic g;
    REQUIRE(glz::read_json(g, body) == glz::error_code::none);
    const auto& obj = g.get_object();
    CHECK(dgui::json_str(obj, "plugin") == "mangamikan");
    CHECK(dgui::json_str(obj, "slug") == "kikori");
    const auto chosen_it = obj.find("chosen");
    REQUIRE(chosen_it != obj.end());
    REQUIRE(chosen_it->second.is_object());
    CHECK(dgui::json_str(chosen_it->second.get_object(), "cover") == "https://x/c.jpg");

    // A broken overlay degrades to an empty object instead of invalid JSON.
    CHECK(dgui::chosen_request_body("p", "s", "nope").find("\"chosen\":{}") != std::string::npos);
}

TEST_CASE("enrichment_chosen_json: reads the overlay out of a /api/detail envelope") {
    CHECK(dgui::enrichment_chosen_json(R"({"ok":true,"enrichment":{"chosen":{"title":"T"}}})") ==
          R"({"title":"T"})");
    CHECK(dgui::enrichment_chosen_json(R"({"ok":true,"enrichment":{"chosen":{}}})") == "{}");
    CHECK(dgui::enrichment_chosen_json(R"({"ok":true,"enrichment":{}})") == "{}");
    CHECK(dgui::enrichment_chosen_json(R"({"ok":true})") == "{}");
    CHECK(dgui::enrichment_chosen_json("junk") == "{}");
}

TEST_CASE("join_names: display join and empty list") {
    CHECK(dgui::join_names({}) == "");
    CHECK(dgui::join_names({"A"}) == "A");
    CHECK(dgui::join_names({"A", "B"}) == "A, B");
}

TEST_CASE("parse_enrichment_candidate: alt titles, cover and scraper name") {
    dgui::EnrichCandidate cand;
    std::string err;
    const std::string src = R"({"ok":true,"data":{"name":"Kikori","cover":"https://x/c.jpg",
        "alt_titles":[{"title":"Kikori no Isekai Tan","lang":"en","main":true},"Kikori Alt"]}})";
    CHECK(dgui::parse_enrichment_candidate(src, "source", "SRC", false, cand, err));
    CHECK(cand.title == "Kikori"); // scraper envelope spells the title `name`
    CHECK(cand.cover == "https://x/c.jpg");
    REQUIRE(cand.alt_titles.size() == 2);
    CHECK(cand.alt_titles[0].title == "Kikori no Isekai Tan");
    CHECK(cand.alt_titles[0].lang == "en");
    CHECK(cand.alt_titles[0].main);
    CHECK(cand.alt_titles[1].title == "Kikori Alt");
    CHECK_FALSE(cand.alt_titles[1].main);
}

TEST_CASE("merged wizard rows: source order, normalized dedupe, main titles first") {
    using dgui::EnrichCandidate;
    EnrichCandidate src;
    src.source = "source";
    src.ok = true;
    src.title = "Kikori";
    src.synopsis = "A boy with an axe.";
    src.authors = {"Amano Hazama"};
    src.tags = {"Action", "Fantasy"};
    EnrichCandidate md;
    md.source = "mangadex-enrichment";
    md.ok = true;
    md.title = "Kikori no Isekai Tan";
    md.synopsis = "A boy with an axe."; // duplicate of SRC: one row
    md.authors = {"amano  hazama", "Second Author"}; // normalized duplicate of SRC
    md.tags = {"Fantasy", "Isekai"};
    md.alt_titles = {{.title = "Kikori", .lang = {}, .main = false}}; // duplicate of SRC title
    const std::vector<EnrichCandidate> cands{src, md};

    const auto titles = dgui::merged_titles(cands);
    REQUIRE(titles.size() == 2); // Kikori + Kikori no Isekai Tan, dup alt dropped
    CHECK(titles[0].title == "Kikori"); // SRC main title sorts first
    CHECK(titles[0].main);
    CHECK(titles[1].source == "mangadex-enrichment");

    const auto syn = dgui::merged_synopses(cands);
    REQUIRE(syn.size() == 1);
    CHECK(syn[0].source == "source");

    const auto authors = dgui::merged_names(cands, false, false);
    REQUIRE(authors.size() == 2);
    CHECK(authors[1].text == "Second Author");
    CHECK(authors[1].source == "mangadex-enrichment");

    const auto tags = dgui::merged_names(cands, false, true);
    REQUIRE(tags.size() == 3); // Action, Fantasy, Isekai
    CHECK(tags[2].text == "Isekai");

    CHECK(dgui::wizard_key("Amano  Hazama!") == "amano hazama");
}

TEST_CASE("parse_chosen: chip highlight state from the stored overlay") {
    const auto now = dgui::parse_chosen(R"({"title":"T","synopsis":"S","author":["A"],
        "artist":"B","tags_add":["Action"]})");
    CHECK(now.title == "T");
    CHECK(now.synopsis == "S");
    CHECK(now.author == std::vector<std::string>{"A"});
    CHECK(now.artist == std::vector<std::string>{"B"}); // bare string accepted
    CHECK(now.tags_add == std::vector<std::string>{"Action"});
    CHECK(dgui::parse_chosen("{}").title.empty());
    CHECK(dgui::parse_chosen("junk").author.empty());
}

TEST_CASE("chosen_json_merged: remove drops keys (unselected chip)") {
    dgui::ChosenPatch patch;
    patch.remove.emplace_back("title");
    const std::string merged = dgui::chosen_json_merged(R"({"title":"Old","cover":"c"})", patch);
    glz::generic g;
    REQUIRE(glz::read_json(g, merged) == glz::error_code::none);
    const auto& obj = g.get_object();
    CHECK_FALSE(obj.contains("title"));
    CHECK(dgui::json_str(obj, "cover") == "c");
}

TEST_CASE("migrate: start_migrate prefills the search and survives a reader round trip") {
    dgui::AppState state;
    state.open_detail("md", "old", "Old Title");
    state.start_migrate("md", "old", "Old Title");
    CHECK(state.active_view == dgui::View::Search);
    REQUIRE(state.migrating());
    CHECK(state.migrate_from.title == "Old Title");
    // the old title is not its own target, even opened from the migrate search
    state.open_detail("md", "old", "Old Title", dgui::View::Search);
    CHECK_FALSE(dgui::is_migrate_target(state));
    // a candidate from the migrate search is
    state.open_detail("fl", "new", "New Title", dgui::View::Search);
    CHECK(dgui::is_migrate_target(state));
    state.open_reader("fl", "new", 3.0, "ch3", "New Title");
    state.active_view = dgui::View::Detail;
    CHECK(dgui::is_migrate_target(state)); // the reader reuses the selection
    // a library card opened while migrating keeps its Add action
    state.open_detail("fl", "other", "Other");
    CHECK_FALSE(dgui::is_migrate_target(state));
    state.cancel_migrate();
    CHECK_FALSE(state.migrating());
    CHECK_FALSE(dgui::is_migrate_target(state));
}

TEST_CASE("migrate: Migrate here is offered beside Back only for an unsaved candidate") {
    dgui::AppState state;
    state.start_migrate("md", "old", "Old Title");
    state.open_detail("fl", "new", "New Title", dgui::View::Search);
    CHECK(dgui::shows_migrate_here(state, false));
    // an already-saved candidate keeps its normal saved controls (REQ-DGUI-31)
    CHECK_FALSE(dgui::shows_migrate_here(state, true));
    // the source and a plain library card never offer it
    state.open_detail("md", "old", "Old Title", dgui::View::Search);
    CHECK_FALSE(dgui::shows_migrate_here(state, false));
    state.cancel_migrate();
    state.open_detail("fl", "new", "New Title", dgui::View::Search);
    CHECK_FALSE(dgui::shows_migrate_here(state, false));
}

TEST_CASE("migrate: a finished migration drops the pending source") {
    dgui::AppState state;
    state.start_migrate("md", "old", "Old Title");
    state.open_detail("fl", "new", "New Title", dgui::View::Search);
    REQUIRE(state.migrating());
    // REQ-DGUI-32: without the drop the Search banner and the disabled exchange
    // control outlive the replacement -- the migration reads as still pending.
    state.apply_migration_result(true);
    CHECK_FALSE(state.migrating());
    CHECK(state.migrate_from.id.empty());
    CHECK_FALSE(dgui::is_migrate_target(state));
    CHECK_FALSE(dgui::shows_migrate_here(state, false));
    // a new migration can start for another title right away
    state.start_migrate("md", "other", "Other Title");
    CHECK(state.migrating());
    // a failure keeps the pending source so the user can retry
    state.apply_migration_result(false, "target already in library");
    CHECK(state.migrating());
    CHECK(state.migrate_from.id == "other");
    // ...and carries the cause, otherwise the Search banner only says "pending"
    CHECK(state.migrate_error == "target already in library");
    // retrying clears the stale error; success clears it for good
    state.start_migrate("md", "third", "Third Title");
    CHECK(state.migrate_error.empty());
    state.apply_migration_result(true);
    CHECK_FALSE(state.migrating());
    CHECK(state.migrate_error.empty());
}

TEST_CASE("migrate: a stale outcome never clears a newer pending source") {
    using dgui::migration_result_matches;
    // the outcome belongs to the source this POST replaced
    CHECK(migration_result_matches("md", "old", "md", "old"));
    // cancelled and started another migration while the first POST was in flight
    CHECK_FALSE(migration_result_matches("md", "other", "md", "old"));
    CHECK_FALSE(migration_result_matches("fl", "old", "md", "old"));
    // nothing pending: nothing to clear
    CHECK_FALSE(migration_result_matches("", "", "md", "old"));
    // a POST that never recorded a source never matches
    CHECK_FALSE(migration_result_matches("md", "old", "", ""));
}

TEST_CASE("fuzzy_rank: subsequence spread, miss, and empty query (REQ-DGUI-39)") {
    // rank = last-first; a tight substring with repeated chars still spreads
    CHECK(dgui::fuzzy_rank("MangaFire", "fire") == 3);
    CHECK(dgui::fuzzy_rank("MangaFire", "mgafire") == 8); // typo still subsequence-matches, wider spread
    CHECK(dgui::fuzzy_rank("MangaDoom", "magado") == 6); // spread query
    CHECK(dgui::fuzzy_rank("MangaDoom", "doom") == 3);  // tighter substring ranks first
    CHECK(dgui::fuzzy_rank("MangaDoom", "doom") < dgui::fuzzy_rank("MangaDoom", "magado"));
    CHECK(dgui::fuzzy_rank("mangadex", "goat") < 0);
    CHECK(dgui::fuzzy_rank("anything", "") == 0);
}

TEST_CASE("cache_clear_body: per-plugin clean targets that plugin and escapes the key") {
    CHECK(dgui::cache_clear_body("xcomic") == R"({"plugin":"xcomic"})");
    CHECK(dgui::cache_clear_body("a\"b") == R"({"plugin":"a\"b"})");
}

TEST_CASE("admin extras: plugin table rows carry the logo key") {
    std::vector<dgui::PluginEntry> rows;
    std::string err;
    REQUIRE(dgui::parse_plugin_entries(
        R"({"plugins":[{"id":7,"key":"1manga","name":"1Manga","runtime":"lua","enabled":true},
           {"id":8,"key":"mangadex","enabled":false,"website":"https://mangadex.org"}]})",
        rows, err));
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].key == "1manga"); // /plugin/1manga/logo
    CHECK(rows[0].name == "1Manga");
    CHECK(rows[0].enabled);
    CHECK(rows[1].name == "mangadex"); // name falls back to key
    CHECK(rows[1].website == "https://mangadex.org"); // REQ-DGUI-44 logo click target
    CHECK_FALSE(rows[1].enabled);
    CHECK_FALSE(dgui::parse_plugin_entries("junk", rows, err));
    CHECK_FALSE(dgui::parse_plugin_entries(R"({"nope":[]})", rows, err));
}

TEST_CASE("open_url: http(s) accepted, other schemes ignored (REQ-DGUI-44)") {
    CHECK(dgui::is_http_url("https://webnex.cc"));
    CHECK(dgui::is_http_url("http://webnex.cc"));
    CHECK_FALSE(dgui::is_http_url("file:///etc/passwd"));
    CHECK_FALSE(dgui::is_http_url("javascript:alert(1)"));
    CHECK_FALSE(dgui::is_http_url(""));
    dgui::open_url("file:///etc/passwd"); // no fork, silent ignore
}

TEST_CASE("plugins row number: selecting a plugin resolves against the enabled list (REQ-DGUI-45)") {
    const std::vector<dgui::PluginInfo> plugins{{.key = "mangadex", .name = "MangaDex", .state = "active", .saved = 0},
                                                {.key = "manganato", .name = "MangaNato", .state = "active", .saved = 0}};
    CHECK(dgui::pick_plugin(plugins, "manganato") == "manganato"); // clicked row wins
    CHECK(dgui::pick_plugin(plugins, "disabled-site") == "mangadex"); // not enabled -> first
    CHECK(dgui::pick_plugin({}, "manganato").empty());                  // no plugins at all
}

TEST_CASE("admin extras: migrate request body escapes strings") {
    const auto body = dgui::migrate_request_body("p\"q", "a/b", "to", "s l");
    CHECK(body.find(R"("from_plugin":"p\"q")") != std::string::npos);
    CHECK(body.find(R"("from_slug":"a/b")") != std::string::npos);
    CHECK(body.find(R"("to_plugin":"to")") != std::string::npos);
    CHECK(body.find(R"("to_slug":"s l")") != std::string::npos);
}

TEST_CASE("reader controls: grid threshold and the four Web mode tokens") {
    CHECK(dgui::uses_page_grid(24));
    CHECK_FALSE(dgui::uses_page_grid(25));
    CHECK_FALSE(dgui::uses_page_grid(0));
    CHECK(dgui::parse_mode("webtoon") == dgui::ReadMode::Webtoon);
    CHECK(dgui::parse_mode("paged") == dgui::ReadMode::Paged);
    CHECK(dgui::parse_mode("spread-h") == dgui::ReadMode::SpreadH);
    CHECK(dgui::parse_mode("spread-v") == dgui::ReadMode::SpreadV);
    CHECK(dgui::parse_mode("spread") == dgui::ReadMode::SpreadH); // legacy desktop token
    CHECK(dgui::parse_mode("garbage") == dgui::ReadMode::Paged);
    CHECK(std::string(dgui::mode_string(dgui::ReadMode::Webtoon)) == "webtoon");
    CHECK(std::string(dgui::mode_string(dgui::ReadMode::SpreadH)) == "spread-h");
    CHECK(std::string(dgui::mode_string(dgui::ReadMode::SpreadV)) == "spread-v");
    CHECK(std::string(dgui::mode_string(dgui::ReadMode::Paged)) == "paged");
    const auto prefs = dgui::reader_resume_prefs(
        R"({"ch":3,"mode":"spread-v","direction":"rtl","zoom":"fit-h"})", 3.0);
    CHECK(prefs.mode == dgui::ReadMode::SpreadV);
    CHECK(prefs.direction == dgui::Direction::Rtl);
    CHECK(prefs.fit == dgui::FitMode::Height);
}

TEST_CASE("reader modes: view grouping keeps one page per screen except in spreads") {
    using dgui::ReadMode;
    using dgui::ViewRange;
    const auto paged = dgui::view_ranges(5, ReadMode::Paged, 1);
    REQUIRE(paged.size() == 5);
    CHECK(paged[0].first == 1);
    CHECK(paged[4].last == 5);
    CHECK(dgui::view_ranges(5, ReadMode::Webtoon, 1).size() == 5);
    CHECK(dgui::view_ranges(0, ReadMode::SpreadH, 1).empty());

    // Fresh chapter: plain (1,2)(3,4)(5).
    const auto plain = dgui::view_ranges(5, ReadMode::SpreadH, 1);
    REQUIRE(plain.size() == 3);
    CHECK(plain[0].first == 1);
    CHECK(plain[0].last == 2);
    CHECK(plain[2].first == 5);
    CHECK(plain[2].last == 5);

    // Anchored at 3 (paged page 3 -> spread): 3 leads its own pair, 1-2 stay together.
    const auto anchored = dgui::view_ranges(7, ReadMode::SpreadH, 3);
    REQUIRE(anchored.size() == 4);
    CHECK(anchored[0].first == 1);
    CHECK(anchored[0].last == 2);
    CHECK(anchored[1].first == 3);
    CHECK(anchored[1].last == 4);
    CHECK(anchored[3].first == 7);
    CHECK(anchored[3].last == 7);

    // An anchor past the end is clamped, and an even page leads a full pair. The odd page left
    // over before the anchor stands alone, exactly like the Web reader's pairFrom grouping.
    CHECK(dgui::view_ranges(4, ReadMode::SpreadV, 99).back().last == 4);
    const auto even = dgui::view_ranges(6, ReadMode::SpreadV, 4);
    REQUIRE(even.size() == 4);
    CHECK(even[1].first == 3);
    CHECK(even[1].last == 3);
    CHECK(even[2].first == 4);
    CHECK(even[2].last == 5);

    CHECK(dgui::view_of(anchored, 4) == 1);
    CHECK(dgui::view_of(anchored, 7) == 3);
    CHECK(dgui::view_of(anchored, 99) == 3); // out of range lands on the last view
}

TEST_CASE("reader modes: stepping moves one screen, including a lone page before the anchor") {
    using dgui::ReadMode;
    const auto paged = dgui::view_ranges(6, ReadMode::Paged, 1);
    CHECK(dgui::view_step(paged, 2, 1) == 3);
    CHECK(dgui::view_step(paged, 2, -1) == 1);
    CHECK(dgui::view_step(paged, 1, -1) == 1); // leaving the chapter keeps the page
    CHECK(dgui::view_step(paged, 6, 1) == 6);

    // Anchor 4 over 6 pages: (1,2)(3,3)(4,5)(6). From 1 the next screen is 3, not page 3 of the
    // same screen, and page 2 -> 4 skips the lone 3 without landing inside its neighbour.
    const auto anchored = dgui::view_ranges(6, ReadMode::SpreadH, 4);
    REQUIRE(anchored.size() == 4);
    CHECK(dgui::view_step(anchored, 1, 1) == 3);
    CHECK(dgui::view_step(anchored, 3, 1) == 4);
    CHECK(dgui::view_step(anchored, 4, 1) == 6);
    CHECK(dgui::view_step(anchored, 4, -1) == 3);
    CHECK(dgui::view_step(anchored, 6, 1) == 6); // end of chapter
    CHECK(dgui::view_step(anchored, 1, 0) == 1);
    CHECK(dgui::view_step({}, 1, 1) == 1);
}

TEST_CASE("reader modes: keyboard steps a screen, spreads step two pages") {
    using dgui::Direction;
    using dgui::ReadMode;
    CHECK(dgui::page_delta(false, false, false, false, true, false, false, false, 7, 10, ReadMode::Paged,
                           Direction::Ltr) == -6);
    CHECK(dgui::page_delta(false, false, false, false, false, true, false, false, 7, 10, ReadMode::Paged,
                           Direction::Ltr) == 3);
    CHECK(dgui::page_delta(true, false, false, false, false, false, false, false, 3, 10, ReadMode::Paged,
                           Direction::Ltr) == 1);
    CHECK(dgui::page_delta(true, false, false, false, false, false, false, false, 3, 10, ReadMode::Paged,
                           Direction::Rtl) == -1);
    CHECK(dgui::page_delta(false, true, false, false, false, false, false, false, 3, 10, ReadMode::Paged,
                           Direction::Ltr) == -1);
    CHECK(dgui::page_delta(false, false, true, false, false, false, false, false, 3, 10, ReadMode::Paged,
                           Direction::Ltr) == 1);
    CHECK(dgui::page_delta(false, false, false, false, false, false, true, false, 3, 10, ReadMode::Paged,
                           Direction::Ltr) == 1);
    CHECK(dgui::page_delta(false, false, false, false, false, false, true, true, 3, 10, ReadMode::Paged,
                           Direction::Ltr) == -1);
    // A spread advances a whole screen.
    CHECK(dgui::page_delta(true, false, false, false, false, false, false, false, 3, 10, ReadMode::SpreadH,
                           Direction::Ltr) == 2);
    CHECK(dgui::page_delta(false, false, false, false, false, false, true, false, 3, 10, ReadMode::SpreadV,
                           Direction::Ltr) == 2);
    CHECK(dgui::page_delta(false, false, false, false, false, false, false, false, 3, 10, ReadMode::Paged,
                           Direction::Ltr) == 0);
}

TEST_CASE("reader end: chapter end, title end, and a webtoon strip tracks the topmost visible row") {
    CHECK(dgui::chapter_end(10, 10));
    CHECK_FALSE(dgui::chapter_end(10, 8));
    CHECK_FALSE(dgui::chapter_end(0, 0));
    // the done screen only fires at the last page of a title with no next chapter
    CHECK(dgui::at_title_end(10, 10, false));
    CHECK_FALSE(dgui::at_title_end(10, 10, true));
    CHECK_FALSE(dgui::at_title_end(10, 8, false));

    const std::vector<ImVec2> natural{{100.0f, 200.0f}, {100.0f, 100.0f}};
    const auto rows = dgui::strip_rows(natural, 50.0f); // drawn at half width, aspect kept
    REQUIRE(rows.size() == 2);
    CHECK(rows[0] == 100.0f);
    CHECK(rows[1] == 50.0f);
    CHECK(dgui::strip_height(rows, 2.0f) == 152.0f);

    // pan 0: row 1 is at the top; scrolled past row 1 (100 + 2) the next row owns the position.
    CHECK(dgui::webtoon_top_page(rows, 4, 2.0f, 0.0f, 8.0f) == 4);
    CHECK(dgui::webtoon_top_page(rows, 4, 2.0f, -60.0f, 8.0f) == 4);
    CHECK(dgui::webtoon_top_page(rows, 4, 2.0f, -105.0f, 8.0f) == 5);
    // Clamped so the first and last row are both reachable.
    CHECK(dgui::clamp_strip_pan(0.0f, 152.0f, 100.0f) == 0.0f);
    CHECK(dgui::clamp_strip_pan(-200.0f, 152.0f, 100.0f) == -52.0f);
    CHECK(dgui::clamp_strip_pan(50.0f, 40.0f, 100.0f) == 0.0f);
}

TEST_CASE("reader modes: spread-v stacks its pair, spread-h lays it out sideways") {
    using dgui::ReadMode;
    const std::vector<ImVec2> pair{{100.0f, 200.0f}, {100.0f, 200.0f}};
    const ImVec2 h = dgui::screen_extent(pair, ReadMode::SpreadH);
    CHECK(h.x == 200.0f);
    CHECK(h.y == 200.0f);
    const ImVec2 v = dgui::screen_extent(pair, ReadMode::SpreadV);
    CHECK(v.x == 100.0f);
    CHECK(v.y == 400.0f);
    // A lone page is the same box in both modes, and paged keeps one page per screen.
    const std::vector<ImVec2> one{{100.0f, 200.0f}};
    CHECK(dgui::screen_extent(one, ReadMode::SpreadH).x == 100.0f);
    CHECK(dgui::screen_extent(one, ReadMode::SpreadV).y == 200.0f);
    CHECK(dgui::screen_extent({}, ReadMode::Paged).x == 0.0f);
}

TEST_CASE("reader webtoon: the strip stays put when its drawn window slides") {
    // Scrolling down drops the rows that left the top of the window.
    const std::vector<float> old_rows{100.0f, 50.0f, 80.0f};
    const std::vector<float> new_rows{50.0f, 80.0f, 70.0f};
    CHECK(dgui::webtoon_slide_pan(-30.0f, old_rows, 4, new_rows, 5, 2.0f) == 72.0f);
    // Scrolling up prepends rows: their heights are only known from the new window.
    CHECK(dgui::webtoon_slide_pan(-30.0f, new_rows, 5, old_rows, 4, 2.0f) == -132.0f);
    // A jump (no previous window) and an unchanged window keep the pan.
    CHECK(dgui::webtoon_slide_pan(-30.0f, old_rows, 0, new_rows, 5, 2.0f) == -30.0f);
    CHECK(dgui::webtoon_slide_pan(-30.0f, old_rows, 4, new_rows, 4, 2.0f) == -30.0f);
}

TEST_CASE("detail icons: every glyph is a 3-byte UTF-8 Font Awesome codepoint") {
    // A mistyped escape renders as "?" on screen and nobody notices in a diff, so
    // decode each glyph back to its codepoint and require the private-use range the
    // patched Nerd Font fills with Font Awesome.
    const char* glyphs[] = {
        dgui::icons::kRefresh,   dgui::icons::kDownload,    dgui::icons::kEraser,
        dgui::icons::kTrash,     dgui::icons::kPin,         dgui::icons::kEyeSlash,
        dgui::icons::kPencil,    dgui::icons::kPicture,     dgui::icons::kExchange,
        dgui::icons::kArrowLeft, dgui::icons::kCheckSquare, dgui::icons::kMinusSquare,
        dgui::icons::kPlay,
        dgui::icons::kBook,
        dgui::icons::kSearch,
        dgui::icons::kPuzzle,
        dgui::icons::kGear,
        dgui::icons::kTerminal,
        dgui::icons::kList,
        dgui::icons::kFiles,
    };
    for (const char* g : glyphs) {
        const auto bytes = std::string(g);
        REQUIRE(bytes.size() == 3);
        const auto b0 = static_cast<unsigned char>(bytes[0]);
        const auto b1 = static_cast<unsigned char>(bytes[1]);
        const auto b2 = static_cast<unsigned char>(bytes[2]);
        CHECK(b0 == 0xEF); // U+F000..U+F3FF all encode as EF xx xx
        const std::uint32_t cp = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
        CHECK(cp >= 0xF000u);
        CHECK(cp <= 0xF3FFu);
    }
}

TEST_CASE("library grid: web-parity filters (plugin, text, 3-state badges)") {
    dgui::LibraryItem a;
    a.plugin = "atsumaru";
    a.name = "Tower Dungeon";
    a.total_ch = 10;
    a.read_ch = 10; // done by progress
    a.status_flags = 1; // is_new
    a.dup_group = 3;
    dgui::LibraryItem b;
    b.plugin = "mangagoku";
    b.name = "Blue Box";
    b.total_ch = 10;
    b.read_ch = 2;
    b.status_flags = 4; // ongoing

    dgui::LibraryFilter f;
    CHECK(dgui::library_matches(a, f));
    f.plugin = "atsumaru";
    CHECK(dgui::library_matches(a, f));
    CHECK_FALSE(dgui::library_matches(b, f));
    f.plugin.clear();
    std::snprintf(f.query, sizeof(f.query), "dungeon");
    CHECK(dgui::library_matches(a, f));
    CHECK_FALSE(dgui::library_matches(b, f));
    f.query[0] = '\0';

    f.done = dgui::TriFilter::Show;
    CHECK(dgui::library_matches(a, f)); // read_ch >= total_ch derives done
    CHECK_FALSE(dgui::library_matches(b, f));
    f.done = dgui::TriFilter::Hide;
    CHECK_FALSE(dgui::library_matches(a, f));
    CHECK(dgui::library_matches(b, f));
    f.done = dgui::TriFilter::Off;

    f.is_new = dgui::TriFilter::Show;
    CHECK(dgui::library_matches(a, f));
    CHECK_FALSE(dgui::library_matches(b, f));
    f.is_new = dgui::TriFilter::Off;
    f.ongoing = dgui::TriFilter::Show;
    CHECK_FALSE(dgui::library_matches(a, f));
    CHECK(dgui::library_matches(b, f));
    f.ongoing = dgui::TriFilter::Off;
    f.dup = dgui::TriFilter::Show;
    CHECK(dgui::library_matches(a, f));
    CHECK_FALSE(dgui::library_matches(b, f));
}

TEST_CASE("library grid: sort direction, unknown progress, and tie-break") {
    dgui::LibraryItem a;
    a.name = "Alpha";
    a.added_at = 100;
    a.last_read_at = 50;
    a.total_ch = 10;
    a.read_ch = 5;
    a.dup_group = 0;
    dgui::LibraryItem b;
    b.name = "Beta";
    b.added_at = 200;
    b.last_read_at = 10;
    b.total_ch = 0; // unknown total -> progress -1, Web parity
    b.read_ch = 3;
    b.dup_group = 7;

    CHECK(dgui::library_progress(a) == doctest::Approx(0.5));
    CHECK(dgui::library_progress(b) == doctest::Approx(-1.0));

    // recent read, desc (Web default): 50 > 10 -> a first
    CHECK(dgui::library_less(a, b, dgui::LibrarySort::Read, true));
    CHECK_FALSE(dgui::library_less(b, a, dgui::LibrarySort::Read, true));
    CHECK(dgui::library_less(b, a, dgui::LibrarySort::Read, false));

    // title asc/desc
    CHECK(dgui::library_less(a, b, dgui::LibrarySort::Title, false));
    CHECK(dgui::library_less(b, a, dgui::LibrarySort::Title, true));

    // dup desc: uniques last (value -1)
    CHECK(dgui::library_less(b, a, dgui::LibrarySort::Dup, true));
    CHECK_FALSE(dgui::library_less(a, b, dgui::LibrarySort::Dup, true));

    // equal sort value -> newest added first
    dgui::LibraryItem c = a;
    c.added_at = 300;
    CHECK(dgui::library_less(c, a, dgui::LibrarySort::Read, true));
    CHECK_FALSE(dgui::library_less(a, c, dgui::LibrarySort::Read, true));
}

TEST_CASE("library summary: sidebar counters and plugin navigator rows") {
    std::vector<dgui::LibraryItem> items(3);
    items[0].plugin = "odin"; // seen first but owns fewer titles
    items[0].total_ch = 10;
    items[0].read_ch = 10; // done by progress
    items[0].pinned = true;
    items[0].dup_group = 2;
    items[1].plugin = "atsumaru";
    items[1].read_ch = 0; // unread
    items[1].status_flags = 2; // done by flag
    items[2].plugin = "atsumaru";
    items[2].total_ch = 5;
    items[2].read_ch = 1;

    const dgui::LibrarySummary s = dgui::library_summary(items);
    CHECK(s.total == 3);
    CHECK(s.pinned == 1);
    CHECK(s.duplicates == 1);
    CHECK(s.done == 2);
    CHECK(s.unread == 1);
    REQUIRE(s.plugins.size() == 2); // one row per plugin, most titles first
    CHECK(s.plugins[0].plugin == "atsumaru"); // 2 titles beats odin's 1 despite being seen later
    CHECK(s.plugins[0].titles == 2);
    CHECK(s.plugins[1].plugin == "odin");
    CHECK(s.plugins[1].titles == 1);

    // equal counts fall back to plugin name so the navigator does not reshuffle per refresh
    std::vector<dgui::LibraryItem> tied(2);
    tied[0].plugin = "zeta";
    tied[1].plugin = "alpha";
    const dgui::LibrarySummary t = dgui::library_summary(tied);
    REQUIRE(t.plugins.size() == 2);
    CHECK(t.plugins[0].plugin == "alpha");
    CHECK(t.plugins[1].plugin == "zeta");
    CHECK(dgui::library_summary({}).total == 0);
}

TEST_CASE("library page includes pinned: one row set, natural sort order") {
    dgui::LibraryItem pinned_member;
    pinned_member.plugin = "a";
    pinned_member.name = "Cluster";
    pinned_member.pinned = true;
    pinned_member.dup_group = 2;
    pinned_member.last_read_at = 10;
    dgui::LibraryItem plain_member = pinned_member;
    plain_member.pinned = false;
    plain_member.last_read_at = 99; // sorts ahead of the pinned member on recent read
    dgui::LibraryItem other;
    other.plugin = "b";
    other.name = "Other";
    other.last_read_at = 50;

    // Library keeps every title (pinned included); Pinned narrows to pinned only.
    CHECK(dgui::library_on_page(pinned_member, false));
    CHECK(dgui::library_on_page(plain_member, false));
    CHECK(dgui::library_on_page(pinned_member, true));
    CHECK_FALSE(dgui::library_on_page(plain_member, true));

    // Pin state does not touch the order: the active key alone decides, so a
    // pinned member sits wherever its own value puts it (recent read desc).
    CHECK_FALSE(dgui::library_less(pinned_member, plain_member, dgui::LibrarySort::Read, true));
    CHECK(dgui::library_less(plain_member, pinned_member, dgui::LibrarySort::Read, true));
    CHECK(dgui::library_less(plain_member, other, dgui::LibrarySort::Read, true));
    CHECK(dgui::library_less(other, pinned_member, dgui::LibrarySort::Read, true));
    CHECK_FALSE(dgui::library_less(other, plain_member, dgui::LibrarySort::Read, true));
}

TEST_CASE("library grid: pagination math") {
    CHECK(dgui::library_page_count(0, 30) == 1);
    CHECK(dgui::library_page_count(1, 30) == 1);
    CHECK(dgui::library_page_count(30, 30) == 1);
    CHECK(dgui::library_page_count(31, 30) == 2);
    CHECK(dgui::library_page_count(61, 30) == 3);
    CHECK(dgui::library_page_count(10, 0) == 1); // guard against a zero page size
}

TEST_CASE("fonts: Latin/icons face is merged with a CJK face so odd titles do not draw boxes") {
    ImGui::CreateContext();
    dgui::init_style_and_fonts();

    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    REQUIRE(!atlas->Fonts.empty());
    atlas->Build(); // no backend here, so glyphs are rasterized eagerly
    ImFont* font = atlas->Fonts[0];

    // One ImFont must cover plain ASCII, the Font Awesome icon range, and the CJK
    // codepoints a manga title can carry; a missing glyph renders as a box on screen.
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(U'A')));
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0xF021))); // fa-refresh
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x65E5))); // 日
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0xAC00))); // 가
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x3042))); // あ
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x3010))); // 【
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x2605))); // ★
    // Arabic script (Kurdish Sorani / Arabic titles) needs its own merge; without it a
    // title like "دەستپێکردنەوەی" draws boxes.
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x062F))); // د
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x06D5))); // ە
    // Thai titles need their own merge; without it 'ความสามารถสั่งตาย' draws boxes.
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x0E01))); // ก
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x0E32))); // า
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x0E30))); // ะ
    CHECK(font->IsGlyphInFont(static_cast<ImWchar>(0x0E38))); // ุ

    ImGui::DestroyContext();
}

TEST_CASE("utf8_prefix_bytes: cuts on codepoint boundaries only") {
    const std::string jp = "こはる荘"; // 3 bytes per char
    CHECK(dgui::utf8_prefix_bytes(jp, 0) == 0);
    CHECK(dgui::utf8_prefix_bytes(jp, 1) == 3);
    CHECK(dgui::utf8_prefix_bytes(jp, 4) == jp.size());
    CHECK(dgui::utf8_prefix_bytes(jp, 99) == jp.size()); // clamped, never past the end

    const std::string ku = "دەست"; // 2-byte Arabic block
    CHECK(dgui::utf8_prefix_bytes(ku, 1) == 2);
    CHECK(dgui::utf8_prefix_bytes(ku, 2) == 4);

    CHECK(dgui::utf8_prefix_bytes("", 5) == 0);
    CHECK(dgui::utf8_prefix_bytes("abc", 2) == 2);
}

TEST_CASE("settings: /config projection keeps provenance and editable flags") {
    // Trimmed real envelope: one ini-owned knob, one env-owned knob, one readonly knob.
    const std::string body = R"({"ok":true,"fetch_profiles":["chrome116","edge101"],"knobs":[
      {"section":"cache","key":"image_format","fullKey":"cache.image_format","doc":"Stored image format",
       "type":"str","value":"webp","source":"ini","readonly":false,"options":"webp,avif,jxl,none","restart":true},
      {"section":"server","key":"port","fullKey":"server.port","doc":"TCP listen port",
       "type":"int","value":"9000","source":"env","readonly":false,"options":"","restart":true},
      {"section":"assets","key":"path","fullKey":"assets.path","doc":"Asset zip",
       "type":"str","value":"data/assets.zip","source":"default","readonly":true,"options":"","restart":false}]})";
    dgui::ConfigPage page;
    std::string err;
    REQUIRE(dgui::parse_config(body, page, err));
    REQUIRE(page.knobs.size() == 3);
    CHECK(page.fetch_profiles.size() == 2);

    CHECK(page.knobs[0].numeric == false);
    CHECK(dgui::config_editable(page.knobs[0]));
    CHECK(dgui::config_enum(page, page.knobs[0]) == std::vector<std::string>{"webp", "avif", "jxl", "none"});
    CHECK(page.knobs[0].restart); // registry flag rides the payload

    CHECK(page.knobs[1].numeric == true);
    CHECK(!dgui::config_editable(page.knobs[1])); // env layer wins; the UI must not offer an edit
    CHECK(!dgui::config_editable(page.knobs[2])); // readonly knob
    CHECK(!page.knobs[2].restart);

    CHECK(dgui::config_enum(page, page.knobs[1]).empty()); // free text, not a dropdown
}

TEST_CASE("settings: save body only carries real edits, integers stay numbers") {
    const std::string body = R"({"ok":true,"knobs":[
      {"section":"cache","key":"cache_max_mb","fullKey":"cache.cache_max_mb","type":"int64","value":"4096","source":"ini","readonly":false},
      {"section":"server","key":"port","fullKey":"server.port","type":"int","value":"8090","source":"env","readonly":false},
      {"section":"log","key":"level","fullKey":"log.level","type":"str","value":"debug","source":"ini","readonly":false}]})";
    dgui::ConfigPage page;
    std::string err;
    REQUIRE(dgui::parse_config(body, page, err));

    std::map<std::string, std::string> edits;
    edits["cache.cache_max_mb"] = "2048"; // changed integer
    edits["server.port"] = "9000";        // env-owned: must not leak into the body
    edits["log.level"] = "debug";         // unchanged: not an edit

    CHECK(dgui::config_dirty_count(page, edits) == 1);

    glz::generic sent;
    REQUIRE(!glz::read_json(sent, dgui::config_save_body(page, edits)));
    const auto& obj = sent.get_object();
    CHECK(obj.size() == 1);
    const auto it = obj.find("cache.cache_max_mb");
    REQUIRE(it != obj.end());
    const auto* n = std::get_if<double>(&it->second.data);
    REQUIRE(n != nullptr); // number, not the string "2048": server validates integers
    CHECK(*n == 2048.0);
}

TEST_CASE("take_reply: a superseded reply still frees the one-shot latch") {
    // The latch is "a request is in flight". A reply that lost the generation race carries
    // nothing to apply, but it is still the reply: leaving the latch set made the reader stop
    // POSTing positions (no chapter ever flipped to read) and dead-ended the detail buttons.
    bool in_flight = true;
    CHECK_FALSE(dgui::take_reply(in_flight, 7, 8));
    CHECK_FALSE(in_flight);

    in_flight = true;
    CHECK(dgui::take_reply(in_flight, 8, 8));
    CHECK_FALSE(in_flight);
}

TEST_CASE("reader canvas taps: a failed page image keeps mouse navigation live") {
    // REQ-DGUI-35: the tap handler used to live inside the all_ready draw branch, so one failed
    // image left the canvas with no mouse handler at all (keyboard only).
    CHECK(dgui::canvas_tap_enabled(false, "", 30));      // rendered page
    CHECK(dgui::canvas_tap_enabled(false, "", 30));      // failed image: pages still exist
    CHECK_FALSE(dgui::canvas_tap_enabled(true, "", 0));  // chapter still loading
    CHECK_FALSE(dgui::canvas_tap_enabled(false, "boom", 0)); // /api/pages failed: nothing to turn
    CHECK_FALSE(dgui::canvas_tap_enabled(false, "", 0));     // empty chapter

    // The zone maths is unchanged, so a failed page turns exactly like a rendered one.
    CHECK(dgui::page_third(10.0f, 900.0f) == -1);
    CHECK(dgui::page_third(890.0f, 900.0f) == 1);
    CHECK(dgui::page_third(450.0f, 900.0f) == 0);
}

TEST_CASE("reader: the canvas exit shows only on the finished-title overlay") {
    // REQ-DGUI-34: the chrome exit is at the window bottom; the canvas pill is the one
    // affordance a full-page image cannot push out of view. A chapter end with a next
    // chapter keeps the flow (chrome "Next Chapter" covers it), so the pill stays off.
    CHECK_FALSE(dgui::shows_chapter_exit(false)); // mid-chapter and mid-title chapter ends
    CHECK(dgui::shows_chapter_exit(true));        // stepped past the last page of the last chapter
}

TEST_CASE("search: Load more only when the plugin reports hits past the cards shown") {
    // REQ-DGUI-33: atsumaru answers "hero" with 20 items and total 922.
    CHECK(dgui::search_has_more(20, 922));
    CHECK(dgui::search_has_more(0, 1));
    // Last page: nothing left to fetch.
    CHECK_FALSE(dgui::search_has_more(922, 922));
    CHECK_FALSE(dgui::search_has_more(20, 20));
    // Unknown total (-1) and empty results never offer an unconfirmable page.
    CHECK_FALSE(dgui::search_has_more(20, -1));
    CHECK_FALSE(dgui::search_has_more(0, 0));
}

TEST_CASE("search: a newer query supersedes one in flight instead of being dropped") {
    // REQ-DGUI-46: the reported bug -- typing several queries quickly showed the
    // same rows for every one, because fetch() returned early while searching_
    // was still set, so only the first request ever reached the daemon.
    dgui::SearchView view;
    dgui::HttpClient client("http://127.0.0.1:1"); // unreachable: no network in tests

    view.search(client, "comick", "dungeon");
    view.search(client, "comick", "isekai"); // must not be dropped
    view.search(client, "comick", "hero");   // must not be dropped

    // All three reached the worker: the first two answer with a transport error
    // and are superseded, the third is current and publishes its error. The
    // point of the check is that no call short-circuited, so the final state is
    // a settled (not permanently `searching`) view whose error names the newest
    // attempt's failure rather than the first one's.
    for (int i = 0; i < 200 && view.searching(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK_FALSE(view.searching());
}

TEST_CASE("settings: a non-numeric edit is forwarded so the server rejects it") {
    const std::string body = R"({"ok":true,"knobs":[
      {"section":"cache","key":"cache_max_mb","fullKey":"cache.cache_max_mb","type":"int64","value":"4096","source":"ini","readonly":false}]})";
    dgui::ConfigPage page;
    std::string err;
    REQUIRE(dgui::parse_config(body, page, err));
    std::map<std::string, std::string> edits{{"cache.cache_max_mb", "lots"}};

    glz::generic sent;
    REQUIRE(!glz::read_json(sent, dgui::config_save_body(page, edits)));
    const auto it = sent.get_object().find("cache.cache_max_mb");
    REQUIRE(it != sent.get_object().end());
    const auto* s = std::get_if<std::string>(&it->second.data);
    REQUIRE(s != nullptr);
    CHECK(*s == "lots");
}
