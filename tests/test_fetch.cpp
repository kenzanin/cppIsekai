// fetch-gate unit tests: pure helpers only -- no live sockets (D6 regression).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "core/browser/chrome.hpp"
#include "core/browser/cloexec.hpp"
#include "core/fetch/fetch.hpp"
#include "core/fetch/fetch_engine.hpp"
#include "core/plugin/fetch_defaults.hpp"
#include "core/plugin/http_client.hpp" // checked_profile: manifest pin -> engine profile

#include <doctest/doctest.h>
#include <spdlog/spdlog.h>

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <string>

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

namespace {

// Same vendored library the daemon defaults to; resolved from the test cwd.
std::string engine_lib() {
    return std::filesystem::path("../../../third_party/isekai-req/libisekai_req.so").lexically_normal().string();
}

} // namespace

TEST_CASE("engine profiles: the library owns canonical spelling") {
    if (!std::filesystem::exists(engine_lib())) {
        MESSAGE("engine library missing, skipping profile resolution");
        return;
    }
    fetch::configure_engine(engine_lib(), "wreq");
    // Any spelling the manifests carry lands on the library's own key.
    CHECK(fetch::resolve_profile("chrome_131") == "chrome131");
    CHECK(fetch::resolve_profile("CHROME 116") == "chrome116");
    CHECK(fetch::resolve_profile("firefox_147") == "firefox147");
    CHECK(fetch::resolve_profile("firefox_135") == "firefox135"); // a real key, not a clamp
    CHECK(fetch::resolve_profile("safari_ios26_2") == "safari_ios26_2");
    CHECK(fetch::resolve_profile("ok_http3_9") == "ok_http3_9");
    // android-ish okhttp names resolve, they do NOT clamp to the chrome default
    // (4ucomics pins ok_http4_12 for its /api/v1 path).
    CHECK(fetch::resolve_profile("ok_http4_12") == "ok_http4_12");
    CHECK(fetch::resolve_profile("ok_http5") == "ok_http5");

    // legacy curl-impersonate spellings the manifests still carry.
    CHECK(fetch::resolve_profile("ff153") == "firefox147");
    CHECK(fetch::resolve_profile("tor145") == "firefox147");

    // wreq stops at chrome149: newer Chrome names take the engine default.
    CHECK(fetch::resolve_profile("chrome_150") == "chrome149");
    CHECK(fetch::resolve_profile("chrome154") == "chrome149");

    // empty / unknown -> engine default
    CHECK(fetch::resolve_profile("") == "chrome149");
    CHECK(fetch::resolve_profile("nope") == "chrome149");
}

TEST_CASE("engine switch: curl has no emulation, rci carries chrome150") {
    if (!std::filesystem::exists(engine_lib())) {
        MESSAGE("engine library missing, skipping engine switch");
        return;
    }
    fetch::configure_engine(engine_lib(), "curl");
    CHECK(fetch::engine_id() == "curl");
    CHECK(fetch::resolve_profile("chrome_131").empty());

    fetch::configure_engine(engine_lib(), "rci");
    CHECK(fetch::engine_id() == "rci");
    CHECK(fetch::resolve_profile("chrome_150") == "chrome150"); // rci goes past wreq's ceiling

    fetch::configure_engine(engine_lib(), "wreq"); // leave the default for later cases
    CHECK(fetch::engine_id() == "wreq");
    CHECK(fetch::resolve_profile("chrome_150") == "chrome149");
}

TEST_CASE("checked_profile keeps the manifest pin as written") {
    // 2026-12: the guard used to downgrade a manifest pin to the host default,
    // and a second table here duplicated the engine's own spelling rules.
    CHECK(plugin::checked_profile("chrome_150", "chrome116") == "chrome_150");
    CHECK(plugin::checked_profile("firefox_135", "chrome116") == "firefox_135");
    CHECK(plugin::checked_profile("chrome116", "chrome116") == "chrome116");
    CHECK(plugin::checked_profile("", "chrome116") == "chrome116");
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

TEST_CASE("engine pin: a request names its engine, the ceiling follows it") {
    if (!std::filesystem::exists(engine_lib())) {
        MESSAGE("engine library missing, skipping engine pin");
        return;
    }
    fetch::configure_engine(engine_lib(), "wreq");
    CHECK(fetch::resolve_profile("chrome_150") == "chrome149");
    // The same pin against rci resolves on rci's own list, not wreq's.
    CHECK(fetch::resolve_profile("chrome_150", "rci") == "chrome150");
    CHECK(fetch::resolve_profile("chrome_131", "rci") == "chrome131");
    CHECK(fetch::resolve_profile("chrome_131") == "chrome131");
}

TEST_CASE("per-plugin engine pin: manifest and config.json override") {
    plugin::FetchDefaults d;
    glz::generic g;
    auto& root = g.data.emplace<glz::generic::object_t>();
    glz::generic engine;
    engine.data = std::string("rci");
    root.insert({"fetch_engine", engine});
    plugin::apply_fetch_defaults(d, g);
    CHECK(d.engine == "rci");

    // config.json wins over the manifest value, tls_client.engine too.
    glz::generic cfg;
    auto& croot = cfg.data.emplace<glz::generic::object_t>();
    glz::generic tls;
    auto& tls_obj = tls.data.emplace<glz::generic::object_t>();
    glz::generic tls_engine;
    tls_engine.data = std::string("wreq");
    tls_obj.insert({"engine", tls_engine});
    croot.insert({"tls_client", tls});
    plugin::apply_fetch_defaults(d, cfg);
    CHECK(d.engine == "wreq");

    // Wrong type is skipped, never a load failure.
    plugin::FetchDefaults e;
    glz::generic bad;
    auto& broot = bad.data.emplace<glz::generic::object_t>();
    glz::generic num;
    num.data = 42.0;
    broot.insert({"fetch_engine", num});
    plugin::apply_fetch_defaults(e, bad);
    CHECK(e.engine.empty());
}

TEST_CASE("browser: no fd outlives exec (xvfb listen-fd regression)") {
    const int fd = ::open("/dev/null", O_RDONLY);
    REQUIRE(fd >= 3);
    browser::cloexec_all();
    // The child reports whether *our* fd number survived the exec. popen's own
    // pipe cannot reuse it: this process still holds it open across the fork.
    const std::string cmd = "sh -c 'test -e /proc/self/fd/" + std::to_string(fd) + " && echo leaked || echo clean'";
    FILE* p = ::popen(cmd.c_str(), "r");
    REQUIRE(p != nullptr);
    char buf[16] = {};
    CHECK(std::fgets(buf, sizeof buf, p) != nullptr);
    ::pclose(p);
    ::close(fd);
    CHECK(std::string(buf).find("clean") != std::string::npos);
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
