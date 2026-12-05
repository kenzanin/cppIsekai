// dgui unit tests: header-only helpers + image decode. No GLFW window, no
// OpenGL context, no daemon, no network -- everything below is pure or
// headless (ImGui context only). Runs from `xmake test test_dgui`.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "app_state.hpp"
#include "http_client.hpp"
#include "image_loader.hpp"

#include <imgui.h>

#include <cstdint>
#include <string>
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
    CHECK(wide.card_h == doctest::Approx(360.192f));     // cover_h + footer 108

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
