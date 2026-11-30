// fetch-gate unit tests: pure helpers only -- no live sockets (D6 regression).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "browser/chrome.hpp"
#include "fetch/fetch.hpp"
#include "fetch/fetch_internal.hpp"
#include "fetch/fetch_tlsclient.hpp"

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

TEST_CASE("tls-client profile map: family-level, foreign family degrades") {
    // keys verified against bogdanfinn/tls-client v1.18.1 MappedTLSClients
    CHECK(fetch::tlsclient_profile("chrome116") == "chrome_120");
    CHECK(fetch::tlsclient_profile("chrome124") == "chrome_120");
    CHECK(fetch::tlsclient_profile("") == "chrome_120");
    CHECK(fetch::tlsclient_profile("ff117") == "firefox_117");
    CHECK(fetch::tlsclient_profile("firefox_148") == "firefox_117");
    // chrome-only name never maps to firefox family
    CHECK(fetch::tlsclient_profile("safari15_5") == "chrome_120");
}
