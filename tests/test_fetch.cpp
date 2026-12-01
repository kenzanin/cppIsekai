// fetch-gate unit tests: pure helpers only -- no live sockets (D6 regression).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "browser/chrome.hpp"
#include "fetch/fetch.hpp"
#include "fetch/fetch_internal.hpp"
#include "fetch/fetch_tlsclient.hpp"
#include "plugin/fetch_defaults.hpp"
#include "plugin/http_client.hpp" // checked_profile: manifest pin vs curl-target guard

#include <msgpack.h>

#include <doctest/doctest.h>
#include <spdlog/spdlog.h>

TEST_CASE("loopback url detection for the proxy exemption") {
    CHECK(fetch::is_loopback_url("http://127.0.0.1:8899/mcp"));
    CHECK(fetch::is_loopback_url("http://localhost:8090/"));
    CHECK(fetch::is_loopback_url("http://[::1]:8890/mcp")); // v6 bracket + port
    CHECK(fetch::is_loopback_url("http://localhost"));      // no port, no path

    CHECK_FALSE(fetch::is_loopback_url("https://comix.to/api/v1/chapters/1"));
    CHECK_FALSE(fetch::is_loopback_url("http://127.0.0.2:8899/mcp")); // near-loopback is not loopback
    CHECK_FALSE(fetch::is_loopback_url("localhost:8899"));            // no scheme: gate always has one
    CHECK_FALSE(fetch::is_loopback_url("http://localhost.example/x")); // suffix host
}

TEST_CASE("image engine manifest normalization") {
    using plugin::ImageEngine;
    const auto legacy_cli = plugin::normalize_image_engine("cli:chrome150");
    CHECK(legacy_cli.engine == ImageEngine::CurlImpersonate);
    CHECK(legacy_cli.profile == "chrome150");

    const auto legacy_curl = plugin::normalize_image_engine("chrome116");
    CHECK(legacy_curl.engine == ImageEngine::TlsClient);
    CHECK(legacy_curl.profile == "chrome116"); // tlsclient_profile() maps it to chrome_120

    const auto pinned = plugin::normalize_image_engine("curl_impersonate", "firefox_135");
    CHECK(pinned.engine == ImageEngine::CurlImpersonate);
    CHECK(pinned.profile == "firefox_135");

    const auto tls = plugin::normalize_image_engine("tls_client");
    CHECK(tls.engine == ImageEngine::TlsClient);
    CHECK(tls.profile.empty());
    CHECK(plugin::image_engine_name(tls.engine) == "tls_client");
    CHECK(plugin::image_engine_name(plugin::ImageEngine::Unset).empty());
}

TEST_CASE("tls-client profile keys pass through to the Go shim") {
    CHECK(fetch::tlsclient_profile("chrome_150") == "chrome_150");
    CHECK(fetch::tlsclient_profile("chrome_154_PSK") == "chrome_154_PSK");
    CHECK(fetch::tlsclient_profile("firefox_135") == "firefox_135");
    CHECK(fetch::tlsclient_profile("safari_ipad_15_6") == "safari_ipad_15_6");

    // Legacy curl-style names still degrade.
    CHECK(fetch::tlsclient_profile("chrome116") == "chrome_120");
    CHECK(fetch::tlsclient_profile("ff153") == "firefox_117");
    CHECK(fetch::tlsclient_profile("") == "chrome_120");
}

TEST_CASE("checked_profile keeps a tls-client key instead of falling back") {
    // 2026-12: a manifest fetch_profile=chrome_150 was silently downgraded to the
    // host default (chrome116) because is_known_target only knew curl targets.
    CHECK(plugin::checked_profile("chrome_150", "chrome116") == "chrome_150");
    CHECK(plugin::checked_profile("firefox_135", "chrome116") == "firefox_135");
    CHECK(plugin::checked_profile("chrome116", "chrome116") == "chrome116");
    CHECK(plugin::checked_profile("not-a-profile", "chrome116") == "chrome116");
}

TEST_CASE("linked engine honours only its own family profiles") {
    using fetch::LinkFamily;
    const auto family = fetch::linked_family();
    if (family == LinkFamily::System) {
        CHECK(fetch::effective_profile("chrome116").empty());
        CHECK(fetch::effective_profile("ff153").empty());
        CHECK(fetch::effective_profile("").empty());
        return;
    }
    const bool chrome = family == LinkFamily::Chrome;
    const char* own = chrome ? "chrome116" : "ff153";
    const char* foreign = chrome ? "ff153" : "chrome116";
    CHECK(fetch::effective_profile("") == own);      // empty -> engine default
    CHECK(fetch::effective_profile(own) == own);     // its own profile passes through
    CHECK(fetch::effective_profile(foreign) == own); // other family degrades to default
}

TEST_CASE("tls-client ABI: msgpack bin carries raw bytes") {
    const std::string raw{static_cast<char>(0xFF), static_cast<char>(0xD8), static_cast<char>(0xFF),
                          static_cast<char>(0xE0), '\0', static_cast<char>(0xBD)};
    msgpack_sbuffer sb;
    msgpack_sbuffer_init(&sb);
    msgpack_packer pk;
    msgpack_packer_init(&pk, &sb, msgpack_sbuffer_write);
    msgpack_pack_bin(&pk, raw.size());
    msgpack_pack_bin_body(&pk, raw.data(), raw.size());

    msgpack_unpacked up;
    msgpack_unpacked_init(&up);
    size_t off = 0;
    REQUIRE(msgpack_unpack_next(&up, sb.data, sb.size, &off) == MSGPACK_UNPACK_SUCCESS);
    CHECK(up.data.type == MSGPACK_OBJECT_BIN);
    CHECK(std::string(up.data.via.bin.ptr, up.data.via.bin.size) == raw);
    msgpack_unpacked_destroy(&up);
    msgpack_sbuffer_destroy(&sb);
}

TEST_CASE("chrome backend args validation (offline legs)") {
    browser::configure(""); // auto-discover; no launch happens for arg errors
    std::string err;
    SUBCASE("non-json args fail fast") {
        CHECK(browser::call("evaluate", "not-json", &err).empty());
        CHECK(err == "browser: args is not a json object");
    }
    SUBCASE("unknown tool named in the error") {
        // Unbooted backend: boot attempt would spawn chrome -- acceptable here,
        // it exits the machine unchanged; assert only the error contract.
        CHECK(browser::call("no_such_tool", R"({"x":1})", &err).empty());
        const bool named = err.find("unknown tool") != std::string::npos;
        const bool nobrowser = err.find("launch failed") != std::string::npos;
        CHECK((named || nobrowser));
    }
}

TEST_CASE("tls-client profile map: exact keys pass through, legacy degrades") {
    // keys verified against bogdanfinn/tls-client v1.18.1 MappedTLSClients
    CHECK(fetch::tlsclient_profile("chrome116") == "chrome_120");
    CHECK(fetch::tlsclient_profile("chrome124") == "chrome_120");
    CHECK(fetch::tlsclient_profile("") == "chrome_120");
    CHECK(fetch::tlsclient_profile("ff117") == "firefox_117");
    CHECK(fetch::tlsclient_profile("firefox_148") == "firefox_148");
    CHECK(fetch::tlsclient_profile("safari_ipad_15_6") == "safari_ipad_15_6");
    // curl-style name never switches to another family
    CHECK(fetch::tlsclient_profile("safari15_5") == "chrome_120");
}

TEST_CASE("per-plugin fetch defaults: precedence and invalid values") {
    plugin::FetchDefaults d;
    glz::generic g;
    auto& root = g.data.emplace<glz::generic::object_t>();
    glz::generic profile;
    profile.data = std::string("ff117");
    root.insert({"fetch_profile", profile});
    glz::generic ua;
    ua.data = std::string("Agent/1");
    root.insert({"user_agent", ua});
    glz::generic bad;
    bad.data = 42.0;
    root.insert({"header_order", bad}); // wrong type: skipped
    glz::generic tls;
    auto& tls_obj = tls.data.emplace<glz::generic::object_t>();
    glz::generic tls_profile;
    tls_profile.data = std::string("firefox_117");
    tls_obj.insert({"profile", tls_profile});
    glz::generic redirects;
    redirects.data = false;
    tls_obj.insert({"follow_redirects", redirects});
    root.insert({"tls_client", tls});
    plugin::apply_fetch_defaults(d, g);

    CHECK(d.profile == "ff117");
    CHECK(d.user_agent == "Agent/1");
    CHECK(d.tls_profile == "firefox_117");
    CHECK_FALSE(d.follow_redirects);
    CHECK(d.header_order.empty());

    CHECK(plugin::effective_profile("chrome124", d, "chrome116") == "chrome124");
    CHECK(plugin::effective_profile("", d, "chrome116") == "ff117");
    CHECK(plugin::effective_user_agent("caller", d) == "caller");
    CHECK(plugin::effective_user_agent("", d) == "Agent/1");
    CHECK(plugin::effective_proxy("host:8080", d) == "host:8080");
    CHECK(plugin::effective_timeout_ms(30000, d) == 30000);
}
