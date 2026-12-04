// fetch-gate unit tests: pure helpers only -- no live sockets (D6 regression).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "browser/chrome.hpp"
#include "fetch/fetch.hpp"
#include "fetch/fetch_wreq.hpp"
#include "plugin/fetch_defaults.hpp"
#include "plugin/http_client.hpp" // checked_profile: manifest pin -> wreq key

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

TEST_CASE("wreq profile map: exact keys pass through, legacy names map") {
    // exact keys from wi_profiles() (wreq 0.6, 133 keys)
    CHECK(fetch::wreq_profile("chrome_131") == "chrome_131");
    CHECK(fetch::wreq_profile("firefox_147") == "firefox_147");
    CHECK(fetch::wreq_profile("safari_ios26_2") == "safari_ios26_2");
    CHECK(fetch::wreq_profile("ok_http3_9") == "ok_http3_9");

    // curl-impersonate spellings the manifests/host still carry
    CHECK(fetch::wreq_profile("chrome116") == "chrome_149");
    CHECK(fetch::wreq_profile("chrome150") == "chrome_149");
    CHECK(fetch::wreq_profile("ff153") == "firefox_147");
    CHECK(fetch::wreq_profile("firefox155") == "firefox_147");
    CHECK(fetch::wreq_profile("safari15_5") == "safari15_5");

    // wreq stops at chrome_149: newer Chrome keys clamp
    CHECK(fetch::wreq_profile("chrome_150") == "chrome_149");
    CHECK(fetch::wreq_profile("chrome_154") == "chrome_149");

    // empty / unknown -> engine default
    CHECK(fetch::wreq_profile("") == "chrome_149");
    CHECK(fetch::wreq_profile("nope") == "chrome_149");
}

TEST_CASE("checked_profile keeps the manifest pin as a wreq key") {
    // 2026-12: a manifest fetch_profile=chrome_150 was silently downgraded to the
    // host default because the guard only knew curl targets.
    CHECK(plugin::checked_profile("chrome_150", "chrome116") == "chrome_149");
    CHECK(plugin::checked_profile("firefox_135", "chrome116") == "firefox_135");
    CHECK(plugin::checked_profile("chrome116", "chrome116") == "chrome_149");
    CHECK(plugin::checked_profile("", "chrome116") == "chrome_149");
    CHECK(plugin::checked_profile("lightpanda", "chrome_149") == "lightpanda"); // renderer passthrough
}

TEST_CASE("per-plugin fetch defaults: precedence and invalid values") {
    plugin::FetchDefaults d;
    glz::generic g;
    auto& root = g.data.emplace<glz::generic::object_t>();
    glz::generic profile;
    profile.data = std::string("chrome_131");
    root.insert({"fetch_profile", profile});
    glz::generic ua;
    ua.data = std::string("Agent/1");
    root.insert({"user_agent", ua});
    glz::generic bad;
    bad.data = 42.0;
    root.insert({"follow_redirects", bad}); // wrong type: skipped
    glz::generic tls;
    auto& tls_obj = tls.data.emplace<glz::generic::object_t>();
    glz::generic tls_profile;
    tls_profile.data = std::string("firefox_147");
    tls_obj.insert({"profile", tls_profile});
    root.insert({"tls_client", tls});
    plugin::apply_fetch_defaults(d, g);

    CHECK(d.profile == "chrome_131");
    CHECK(d.user_agent == "Agent/1");
    CHECK(d.tls_profile == "firefox_147");
    CHECK(d.follow_redirects); // bad type ignored

    CHECK(plugin::effective_profile("chrome_124", d, "chrome116") == "chrome_124");
    CHECK(plugin::effective_profile("", d, "chrome116") == "chrome_131");
    CHECK(plugin::effective_user_agent("caller", d) == "caller");
    CHECK(plugin::effective_user_agent("", d) == "Agent/1");
    CHECK(plugin::effective_proxy("host:8080", d) == "host:8080");
    CHECK(plugin::effective_timeout_ms(30000, d) == 30000);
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
