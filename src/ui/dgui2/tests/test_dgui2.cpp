// Pure logic of the webview shell: the daemon URL normalizer. No window, no
// daemon -- webview itself needs a display.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "url.hpp"

TEST_CASE("dgui2 url: empty argument means the local daemon") {
    CHECK(dgui2::daemon_url("") == "http://127.0.0.1:8090");
}

TEST_CASE("dgui2 url: a scheme-less host gets http://") {
    CHECK(dgui2::daemon_url("127.0.0.1:9090") == "http://127.0.0.1:9090");
}

TEST_CASE("dgui2 url: trailing slashes are trimmed, an explicit scheme is kept") {
    CHECK(dgui2::daemon_url("http://127.0.0.1:8090/") == "http://127.0.0.1:8090");
    CHECK(dgui2::daemon_url("http://127.0.0.1:8090//") == "http://127.0.0.1:8090");
    CHECK(dgui2::daemon_url("https://example.test") == "https://example.test");
}
