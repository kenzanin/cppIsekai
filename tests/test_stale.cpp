#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <glaze/glaze.hpp>

#include <atomic>
#include <barrier>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <thread>

#include "core/stale.hpp"
#include "core/store/store.hpp"

namespace fs = std::filesystem;

namespace {

struct TempRoot {
    fs::path path;
    TempRoot()
        : path(fs::temp_directory_path() /
               ("cppisekai_stale_test_" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        fs::create_directories(path);
    }
    ~TempRoot() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

Store store_at(const fs::path& root) { return Store((root / "test.db").string()); }

// library-ownership 3.3: the gates key on the registry -- register the fake ids
// so call_cached treats them as live plugins.
void reg(Store& store, const std::string& id) { store.upsert_plugin(id, id, "1", "", "lua"); }

// The seam: scripted call outcomes; empty script slot = failing call.
struct FakeCall {
    std::string good;  // ok:true envelope, handed out while `succeed` holds
    std::string error; // ok:false envelope
    bool succeed{true};
    int calls{};

    std::string operator()() {
        ++calls;
        return succeed ? good : error;
    }
};

// Substring shields against key-order churn while still proving data + flag.
bool has(std::string_view hay, std::string_view needle) { return hay.find(needle) != std::string_view::npos; }

} // namespace

TEST_CASE("stale: success persists, then failing call serves last-good + cached:true") {
    TempRoot root;
    Store store = store_at(root.path);
    reg(store, "mangadex");
    reg(store, "mangadex");
    FakeCall call{R"({"ok":true,"data":{"titles":["one piece"]}})", R"({"ok":false,"error":"offline"})"};

    const std::string first = call_cached(store, "mangadex", "search", R"({"q":"one piece"})", std::ref(call));
    CHECK(has(first, R"("ok":true)"));
    CHECK(call.calls == 1);
    // ttl=0 expires the row: still served local-first, flagged cached.
    store.api_cache_put("mangadex", stale_key("mangadex", "search", R"({"q":"one piece"})"),
                        R"({"q":"one piece"})", first, 1, 0);

    call.succeed = false; // plugin goes dark; irrelevant -- the row wins
    const std::string second = call_cached(store, "mangadex", "search", R"({"q":"one piece"})", std::ref(call));
    REQUIRE(has(second, R"("cached":true)")); // expired-row flag, top level
    CHECK(has(second, R"("titles":["one piece"])")); // last-good body intact
    CHECK(has(second, R"("ok":true)"));
    CHECK(call.calls == 1); // local-first: any cached row wins, plugin not called
}

TEST_CASE("stale: fresh row within ttl is served without calling the plugin") {
    TempRoot root;
    Store store = store_at(root.path);
    reg(store, "m");
    FakeCall call{R"({"ok":true,"data":{"n":1}})", R"({"ok":false,"error":"offline"})"};

    CHECK(call_cached(store, "m", "search", R"({"q":"x"})", std::ref(call)) != "{}");
    CHECK(call.calls == 1);
    const std::string second = call_cached(store, "m", "search", R"({"q":"x"})", std::ref(call));
    CHECK(call.calls == 1); // fresh hit: no second plugin call
    CHECK(has(second, R"("n":1)"));
    CHECK(!has(second, "cached")); // fresh serve carries no flag
}

TEST_CASE("stale: expired row is served local-first, plugin not called") {
    TempRoot root;
    Store store = store_at(root.path);
    reg(store, "m");
    // ttl_s <= 0 => always expired (test hook via direct put); local-first
    // still serves it and flags cached:true so the UI can offer Update.
    store.api_cache_put("m", stale_key("m", "search", R"({"q":"x"})"), R"({"q":"x"})",
                        R"({"ok":true,"data":{"n":"old"}})", 1, 0);
    FakeCall call{R"({"ok":true,"data":{"n":"new"}})", R"({"ok":false,"error":"offline"})"};

    const std::string res = call_cached(store, "m", "search", R"({"q":"x"})", std::ref(call));
    CHECK(call.calls == 0); // page opens never reach the network with a row present
    CHECK(has(res, R"("n":"old")"));
    CHECK(has(res, R"("cached":true)"));
}

TEST_CASE("stale: permuted query order is one entry") {
    TempRoot root;
    Store store = store_at(root.path);
    reg(store, "m");
    FakeCall call{R"({"ok":true,"data":{"n":1}})", R"({"ok":false,"error":"offline"})"};

    const std::string first = call_cached(store, "m", "chapters", R"({"a":"1","b":"2"})", std::ref(call));
    // age past ttl so stale path is exercised
    store.api_cache_put("m", stale_key("m", "chapters", R"({"a":"1","b":"2"})"),
                        R"({"a":"1","b":"2"})", first, 1, 0);
    call.succeed = false;
    const std::string stale = call_cached(store, "m", "chapters", R"({"b":"2","a":"1"})", std::ref(call));
    CHECK(has(stale, R"("cached":true)")); // same entry despite key order
    CHECK(has(stale, R"("n":1)"));
}

TEST_CASE("stale: method outside opt-in passes through, nothing cached") {
    TempRoot root;
    Store store = store_at(root.path);
    reg(store, "m");
    FakeCall call{R"({"ok":true,"data":{}})", "", true};

    const std::string res = call_cached(store, "m", "feed", R"({"x":"1"})", std::ref(call));
    CHECK(res == call.good); // verbatim, no envelope shaping
    CHECK_FALSE(store.api_cache_get("m", stale_key("m", "feed", R"({"x":"1"})")).has_value());
    CHECK(call.calls == 1);
}

TEST_CASE("stale: failure with no last-good returns the error envelope") {
    TempRoot root;
    Store store = store_at(root.path);
    reg(store, "m");
    FakeCall call{"", R"({"ok":false,"error":"offline"})", false};

    const std::string res = call_cached(store, "m", "detail", R"({"id":"7"})", std::ref(call));
    CHECK(has(res, R"("ok":false)")); // honest failure, no fake cached flag
    CHECK(!has(res, "cached"));
}

TEST_CASE("stale: concurrent cold misses share one upstream call") {
    TempRoot root;
    const std::string db = (root.path / "test.db").string();
    {
        Store init(db);
        reg(init, "m");
    }
    Store s1(db), s2(db);
    std::barrier gate(2);
    std::atomic<int> calls{0};
    auto call = [&]() {
        calls.fetch_add(1);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        return std::string(R"({"ok":true,"data":{"n":1}})");
    };
    std::string r1, r2;
    std::thread t1([&] {
        gate.arrive_and_wait();
        r1 = call_cached(s1, "m", "search", R"({"q":"same"})", call);
    });
    std::thread t2([&] {
        gate.arrive_and_wait();
        r2 = call_cached(s2, "m", "search", R"({"q":"same"})", call);
    });
    t1.join();
    t2.join();
    CHECK(calls.load() == 1);
    CHECK(has(r1, R"("n":1)"));
    CHECK(has(r2, R"("n":1)"));
}

// Link stub: call_cached's ttl hook (stale.hpp effective_ttl) references
// Host::cache_ttl_seconds, but this target links STORE_SRC only -- the plugin
// Host TU would drag sol2/lua/quickjs into a pure store test. Every case here
// passes plugins == nullptr, so the hook never runs.
std::int64_t plugin::Host::cache_ttl_seconds(const std::string&, const std::string&) const { return 0; }
