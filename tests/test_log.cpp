#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <chrono>

#include "core/log/log.hpp"

namespace fs = std::filesystem;

namespace {
std::string temp_log(const std::string& tag) {
    return (fs::temp_directory_path() /
            ("cppisekai-logtest-" + tag + "-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log"))
        .string();
}

void wipe(const std::string& path) {
    std::error_code ec;
    fs::remove(path, ec);
    for (int i = 1; i <= 4; ++i) {
        fs::remove(path + "." + std::to_string(i), ec);
    }
}
} // namespace

TEST_CASE("log: rotation threshold bounds file count and keeps active path") {
    const std::string path = temp_log("rotate");
    wipe(path);
    {
        LogBuffer lb(path, 64, 2);
        for (int i = 0; i < 50; ++i) {
            log_queue().enqueue(std::string(40, 'x') + "\n");
        }
        lb.drain();
    }
    CHECK(fs::exists(path));
    CHECK(fs::exists(path + ".1"));
    CHECK_FALSE(fs::exists(path + ".3"));
    wipe(path);
}

TEST_CASE("log: rotation disabled preserves single-file behavior") {
    const std::string path = temp_log("off");
    wipe(path);
    {
        LogBuffer lb(path, 0, 2);
        for (int i = 0; i < 20; ++i) {
            log_queue().enqueue(std::string(40, 'x') + "\n");
        }
        lb.drain();
    }
    CHECK(fs::exists(path));
    CHECK_FALSE(fs::exists(path + ".1"));
    wipe(path);
}
