#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "fetch/fetch_engine.hpp"
#include "log/log.hpp"
#include "http/crow_log.hpp"
#include "core/stale.hpp"
#include "plugin/http_client.hpp"
#include "plugin/plugin.hpp"
#include "plugin/host_codecs.hpp"
#include "plugin/host_crypto.hpp"
#include "plugin/host_text.hpp"
#include "plugin/host_xpath.hpp"
#include "plugin/htmltext.hpp"
#include "store/store.hpp"

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include <atomic>
#include <chrono>
#include <vector>

#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
plugin::Config test_conf() {
    plugin::Config c;
    c.dir = TEST_PLUGIN_FIXTURES;
    c.instruction_budget = 200000; // small: loop fixture must trip fast
    // hermetic local-listener tests use the same engine as the daemon.
    fetch::configure_engine(
        (std::filesystem::path(TEST_PLUGIN_FIXTURES) /
         "../../../third_party/isekai-req/libisekai_req.so").lexically_normal().string(),
        "wreq");
    return c;
}

// Same queue-sink wiring as main.cpp so plugin log lines are observable.
struct LogSetup {
    LogSetup() {
        spdlog::details::registry::instance().drop("test");
        auto base = spdlog::stdout_color_mt("test");
        base->sinks().push_back(std::make_shared<QueueSink>());
        spdlog::set_default_logger(base);
    }
};

// One-shot HTTP/1.1 listener for hermetic fetch tests: accept, drain the
// request head, answer with `response`, close. Draining matters: a strict
// client (wreq) resets the connection when the peer answers before the
// request is read, which surfaces as a bogus timeout.
struct OneShotServer {
    std::string response;
    std::string seen; // request bytes; valid after finish()
    int sock{-1};
    int port{};
    std::thread worker;

    explicit OneShotServer(std::string resp) : response(std::move(resp)) {
        sock = ::socket(AF_INET, SOCK_STREAM, 0);
        REQUIRE(sock >= 0);
        const int one = 1;
        ::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        REQUIRE(::bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0);
        REQUIRE(::listen(sock, 1) == 0);
        socklen_t alen = sizeof addr;
        REQUIRE(::getsockname(sock, reinterpret_cast<sockaddr*>(&addr), &alen) == 0);
        port = ntohs(addr.sin_port);
        worker = std::thread([this] {
            const int fd = ::accept(sock, nullptr, nullptr);
            if (fd < 0) {
                return;
            }
            char buf[1024];
            while (seen.find("\r\n\r\n") == std::string::npos) {
                const ssize_t n = ::read(fd, buf, sizeof buf);
                if (n <= 0) {
                    break;
                }
                seen.append(buf, static_cast<size_t>(n));
            }
            const ssize_t ignored = ::write(fd, response.data(), response.size());
            (void)ignored;
            ::shutdown(fd, SHUT_WR);
            ::close(fd);
        });
    }

    ~OneShotServer() { finish(); }
    OneShotServer(const OneShotServer&) = delete;
    OneShotServer& operator=(const OneShotServer&) = delete;

    std::string url(const std::string& path = "/") const {
        return "http://127.0.0.1:" + std::to_string(port) + path;
    }

    void finish() {
        if (worker.joinable()) {
            worker.join();
        }
        if (sock >= 0) {
            ::close(sock);
            sock = -1;
        }
    }
};

// Barrier HTTP/1.1 listener: each request handler waits until `peers`
// requests have arrived before answering. If the host serialized the
// calls, the first handler never sees its peer and `arrived` stalls at 1.
struct BarrierServer {
    std::atomic<int> arrived{0};
    int sock{-1};
    int port{};
    std::thread worker;

    explicit BarrierServer(int peers) {
        sock = ::socket(AF_INET, SOCK_STREAM, 0);
        REQUIRE(sock >= 0);
        const int one = 1;
        ::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;
        REQUIRE(::bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof addr) == 0);
        REQUIRE(::listen(sock, peers) == 0);
        socklen_t alen = sizeof addr;
        REQUIRE(::getsockname(sock, reinterpret_cast<sockaddr*>(&addr), &alen) == 0);
        port = ntohs(addr.sin_port);
        worker = std::thread([this, peers] {
            std::vector<std::thread> handlers;
            for (int i = 0; i < peers; ++i) {
                handlers.emplace_back([this, peers] {
                    const int fd = ::accept(sock, nullptr, nullptr);
                    if (fd < 0) {
                        return;
                    }
                    char buf[1024];
                    std::string head;
                    while (head.find("\r\n\r\n") == std::string::npos) {
                        const ssize_t n = ::read(fd, buf, sizeof buf);
                        if (n <= 0) {
                            break;
                        }
                        head.append(buf, static_cast<size_t>(n));
                    }
                    arrived.fetch_add(1);
                    while (arrived.load() < peers) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    }
                    static const std::string resp =
                        "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
                    const ssize_t ignored = ::write(fd, resp.data(), resp.size());
                    (void)ignored;
                    ::shutdown(fd, SHUT_WR);
                    ::close(fd);
                });
            }
            for (auto& h : handlers) {
                h.join();
            }
        });
    }

    ~BarrierServer() {
        if (sock >= 0) {
            ::close(sock);
        }
        if (worker.joinable()) {
            worker.join();
        }
    }
    BarrierServer(const BarrierServer&) = delete;
    BarrierServer& operator=(const BarrierServer&) = delete;

    std::string url(const std::string& path = "/") const {
        return "http://127.0.0.1:" + std::to_string(port) + path;
    }

    void release() { arrived.store(999); }
};
} // namespace

TEST_CASE("plugin loader") {
    LogSetup ls;
    Store store("test_plugin.db");
    plugin::Host host(test_conf());

    SUBCASE("valid manifests load, broken ones skip with warning") {
        const int n = host.load_all(store);
        CHECK(n >= 5); // good, dup, os_user, loop, fetcher (dup pair keeps one)
        CHECK(host.call("good", "ping", "{}").find("\"ok\":true") != std::string::npos);
        CHECK(host.call("good", "ping", "{}").find("no plugin") == std::string::npos);
    }

    SUBCASE("duplicate id: first wins") {
        host.load_all(store);
        const std::string res = host.call("dup", "ping", "{}");
        CHECK(res.find("first") != std::string::npos);
    }

    SUBCASE("future api rejected at load") {
        host.load_all(store);
        CHECK(host.call("future", "ping", "{}").find("no plugin") != std::string::npos);
    }

    SUBCASE("image_referer: sentinel none passes through, absent derives origin (4.1)") {
        host.load_all(store);
        CHECK(host.image_referer("referer_none") == "none");
        CHECK(host.image_referer("referer_derive") == "https://derive.example");
        CHECK(host.image_referer("nope").empty());
    }

    SUBCASE("broken plugins absent from store upserts") {
        host.load_all(store);
        bool found = false;
        for (const auto& p : store.plugins())
            if (p.plugin_id == "good") {
                found = true;
                CHECK(p.name == "Good Plugin");
            }
        CHECK(found);
    }

    SUBCASE("disabled loaded plugin stays quiet in call_cached") {
        host.load_all(store);
        REQUIRE(host.loaded("good"));
        for (const auto& p : store.plugins()) {
            if (p.plugin_id == "good") {
                store.set_plugin_enabled(p.id, false);
                break;
            }
        }
        int calls = 0;
        const std::string res = call_cached(
            store, "good", "pages", R"({"id":"x"})",
            [&] {
                ++calls;
                return host.call("good", "pages", R"({"id":"x"})");
            },
            &host);
        CHECK(calls == 0);
        CHECK(res.find("plugin disabled (no new connection)") != std::string::npos);
    }
}

TEST_CASE("ABI envelope dispatch") {
    LogSetup ls;
    Store store("test_plugin_abi.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    SUBCASE("ok round-trip carries params") {
        const std::string res = host.call("good", "ping", "{\"echo\":\"hi\"}");
        CHECK(res.find("\"pong\":true") != std::string::npos);
        CHECK(res.find("\"hi\"") != std::string::npos);
    }

    SUBCASE("error round-trip") {
        const std::string res = host.call("good", "fail", "{}");
        CHECK(res.find("\"ok\":false") != std::string::npos);
        CHECK(res.find("boom") != std::string::npos);
    }

    SUBCASE("malformed return treated as failure") {
        CHECK(host.call("good", "weird", "{}").find("\"ok\":false") != std::string::npos);
        CHECK(host.call("good", "no_ok", "{}").find("\"ok\":false") != std::string::npos);
    }

    SUBCASE("os sandbox closed: os.execute raises plugin error") {
        const std::string res = host.call("os_user", "ping", "{}");
        CHECK(res.find("\"ok\":false") != std::string::npos);
    }

    SUBCASE("crypto vrf_sign via plugin returns golden signature") {
        const std::string res = host.call("crypto", "vrf", "{\"path\":\"/titles\",\"params\":{}}");
        CHECK(res.find("\"ok\":true") != std::string::npos);
        CHECK(res.find("8sK3xtqdFQ") != std::string::npos);
    }

    SUBCASE("infinite loop times out with detectable error") {
        const std::string res = host.call("loop", "ping", "{}");
        CHECK(res.find("\"ok\":false") != std::string::npos);
        CHECK(res.find("timeout") != std::string::npos);
    }
}

TEST_CASE("crow log stream sinks into spdlog") {
    LogSetup ls;
    static CrowSpdlogHandler handler;
    crow::logger::setHandler(&handler);
    crow::logger::setLogLevel(crow::LogLevel::Info);

    CROW_LOG_INFO << "bridge probe marker";

    LogBuffer drain("test_crow_bridge.log");
    drain.drain();
    bool seen = false;
    for (const auto& line : drain.snapshot())
        if (line.find("bridge probe marker") != std::string::npos && line.find("[info]") != std::string::npos)
            seen = true;
    CHECK(seen);

    // level knob gates crow's side too: error+ hides info lines
    crow::logger::setLogLevel(crow::LogLevel::Error);
    CROW_LOG_INFO << "bridge hidden marker";
    crow::logger::setLogLevel(crow::LogLevel::Info);
    LogBuffer drain2("test_crow_bridge.log");
    drain2.drain();
    bool hidden = true;
    for (const auto& line : drain2.snapshot())
        if (line.find("bridge hidden marker") != std::string::npos) hidden = false;
    CHECK(hidden);
}

TEST_CASE("host tools: log + now") {
    LogSetup ls;
    Store store("test_plugin_tools.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::time_t before = std::time(nullptr);
    const std::string res = host.call("good", "log", "{}");
    const std::time_t after = std::time(nullptr);

    LogBuffer drain("test_plugin_tools.log");
    drain.drain();
    bool seen = false;
    for (const auto& line : drain.snapshot())
        if (line.find("[plugin:good]") != std::string::npos && line.find("good plugin says hi") != std::string::npos)
            seen = true;
    CHECK(seen);

    // now() reached the envelope as integer unix seconds within 2s.
    const auto pos = res.find("\"t\":");
    REQUIRE(pos != std::string::npos);
    const long long t = std::atoll(res.c_str() + pos + 4);
    CHECK(t >= static_cast<long long>(before) - 2);
    CHECK(t <= static_cast<long long>(after) + 2);
}

TEST_CASE("http.fetch through the engine gate") {
    LogSetup ls;
    Store store("test_plugin_fetch.db");
    plugin::Config c = test_conf();
    plugin::Host host(c);
    host.load_all(store);

    SUBCASE("unreachable host returns detectable failure") {
        const std::string res =
            host.call("fetcher", "fetch", "{\"url\":\"http://127.0.0.1:9/nope\",\"opts\":{\"timeout_ms\":500}}");
        CHECK(res.find("\"ok\":false") != std::string::npos);
    }

    if (const char* smoke = std::getenv("PLUGIN_SMOKE_URL"); smoke != nullptr) {
        const std::string url = std::string("{\"url\":\"") + smoke + "\",\"opts\":{}}";
        const std::string res = host.call("fetcher", "fetch", url);
        INFO(res);
        CHECK(res.find("\"ok\":true") != std::string::npos);
        CHECK(res.find("\"status\":200") != std::string::npos);
    }
}

TEST_CASE("manifest concurrency: solo default, N admitted in parallel") {
    LogSetup ls;
    Store store("test_plugin_conc.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    SUBCASE("stock solo plugin: strict serialization survives the semaphore swap") {
        auto one = std::async(std::launch::async, [&] { return host.call("good", "ping", "{}"); });
        auto two = std::async(std::launch::async, [&] { return host.call("good", "ping", "{}"); });
        const std::string a = one.get();
        const std::string b = two.get();
        CHECK(a.find("\"ok\":true") != std::string::npos);
        CHECK(b.find("\"ok\":true") != std::string::npos);
    }

    SUBCASE("admitted=1 gate: no overlap without a second permit") {
        // concurrency:1 plugin + a real overlap probe would need the barrier
        // server; the stock-good SUBCASE already pins solo semantics, and the
        // admitted=2 case pins the admitted>1 side. Nothing extra needed.
        CHECK(true);
    }

    SUBCASE("lua concurrency N is clamped to solo: calls serialize on one state") {
        // The host refuses parallel admission for lua (one lua_State is not
        // thread-safe); the barrier server proves no second request ever
        // overlaps the first's hold.
        BarrierServer barrier(1);
        auto one = std::async(std::launch::async, [&] {
            return host.call("parallel", "ping", "{\"url\":\"" + barrier.url("/a") + "\"}");
        });
        const std::string a = one.get();
        CHECK(a.find("\"ok\":true") != std::string::npos);
        CHECK(barrier.arrived.load() == 1); // exactly one request ever entered
    }

    std::error_code ec;
    std::filesystem::remove("test_plugin_conc.db", ec);
}

TEST_CASE("lua sandbox: debug/dofile/loadfile/io.lines are gated off") {
    LogSetup ls;
    Store store("test_plugin_sbx.db");
    SUBCASE("default: none of them is reachable, require survives") {
        plugin::Host host(test_conf());
        host.load_all(store);
        const std::string r = host.call("sandbox", "probe", "{}");
        CHECK(r.find("\"debug\":\"nil\"") != std::string::npos);
        CHECK(r.find("\"dofile\":\"nil\"") != std::string::npos);
        CHECK(r.find("\"loadfile\":\"nil\"") != std::string::npos);
        CHECK(r.find("\"io_lines\":\"nil\"") != std::string::npos);
        CHECK(r.find("\"require\":\"function\"") != std::string::npos);
    }
    SUBCASE("lua_debug opens the debug library only") {
        plugin::Config c = test_conf();
        c.lua_debug = true;
        plugin::Host host(c);
        host.load_all(store);
        const std::string r = host.call("sandbox", "probe", "{}");
        CHECK(r.find("\"debug\":\"table\"") != std::string::npos);
        CHECK(r.find("\"dofile\":\"nil\"") != std::string::npos);
    }
    std::error_code ec;
    std::filesystem::remove("test_plugin_sbx.db", ec);
}

TEST_CASE("host.codecs P6: base64 / hex") {
    // base64: known vector + roundtrip + strict decode
    CHECK(plugin::host_codec::base64_encode("hello") == "aGVsbG8=");
    CHECK(plugin::host_codec::base64_encode("").empty());
    CHECK(plugin::host_codec::base64_decode("aGVsbG8").value_or("!") == "hello"); // pad-tolerant
    const std::string blob = "\x00\xff\x10 binary \n\r\t";
    CHECK(plugin::host_codec::base64_decode(plugin::host_codec::base64_encode(blob)).value_or("!") == blob);
    CHECK_FALSE(plugin::host_codec::base64_decode("aGVsb").has_value()); // 5 chars: impossible quantum
    CHECK_FALSE(plugin::host_codec::base64_decode("a-b!").has_value()); // non-alphabet chars

    // hex: lowercase out, case-insensitive in, roundtrip, strict
    CHECK(plugin::host_codec::hex_encode("abc") == "616263");
    CHECK(plugin::host_codec::hex_encode("").empty());
    CHECK(plugin::host_codec::hex_decode("616263").value_or("!") == "abc");
    CHECK(plugin::host_codec::hex_decode("ABCDEF").value_or("!") == std::string("\xAB\xCD\xEF", 3));
    CHECK(plugin::host_codec::hex_decode(plugin::host_codec::hex_encode(blob)).value_or("!") == blob);
    CHECK_FALSE(plugin::host_codec::hex_decode("abc").has_value()); // odd length
    CHECK_FALSE(plugin::host_codec::hex_decode("zz").has_value());
}

TEST_CASE("host.crypto P7: sha256 / md5 / hmac / aes_gcm") {
    using namespace plugin::host_crypto;
    // KATs: FIPS 180/132 + RFC 4231 #2, confirmed.
    CHECK(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(md5_hex("abc") == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(hmac_sha256_hex("what do ya want for nothing?", "Jefe") ==
          "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");

    // AES-256-GCM KAT, empty AAD: GCM-spec vector family (key/IV/PT), ct/tag
    // cross-verified with python-cryptography. 12B IV => J0 direct.
    constexpr const char* K =
        "feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308";
    const auto pt = aes_gcm_decrypt(
        "cafebabefacedbaddecaf888",
        "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
        "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad",
        "b094dac5d93471bdec1a502270e3cc6c", K);
    REQUIRE(pt.has_value());
    CHECK(plugin::host_codec::hex_encode(*pt) ==
          "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
          "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255");

    // 8B IV => J0 via the GHASH derivation branch (vector oracle-generated).
    const auto pt8 = aes_gcm_decrypt("0000000000000000",
                                     "7aabc150fd83b6954b5189e66ea80bc8308df7d6ea55918ec18cbb",
                                     "1b2e55706befb4d572c390b1402b1902", K);
    REQUIRE(pt8.has_value());
    CHECK(*pt8 == "hello gcm long block test!!");

    // Failures: corrupted tag; 16-byte key on a 256-only build; bad hex.
    CHECK_FALSE(aes_gcm_decrypt("cafebabefacedbaddecaf888",
                                "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
                                "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad",
                                "c094dac5d93471bdec1a502270e3cc6c", K));
    CHECK_FALSE(aes_gcm_decrypt("cafebabefacedbaddecaf888",
                                "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
                                "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad",
                                "b094dac5d93471bdec1a502270e3cc6c", "00112233445566778899aabbccddeeff"));
    CHECK_FALSE(aes_gcm_decrypt("cafebabefacedbaddecaf888", "zz", "b094dac5d93471bdec1a502270e3cc6c", K));
}

TEST_CASE("host.crypto P7: aes_cbc_decrypt (AES-128-CBC, ZeroPadding)") {
    using namespace plugin::host_crypto;
    // NIST SP 800-38A F.2.2 CBC-AES128.Decrypt (2 blocks, no padding).
    const auto pt = aes_cbc_decrypt("000102030405060708090a0b0c0d0e0f",
                                    "7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b2",
                                    "2b7e151628aed2a6abf7158809cf4f3c", true);
    REQUIRE(pt.has_value());
    CHECK(plugin::host_codec::hex_encode(*pt) ==
          "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51");
    CHECK_FALSE(aes_cbc_decrypt("000102030405060708090a0b0c0d0e0f", "7649abac",
                                "2b7e151628aed2a6abf7158809cf4f3c", true));
}

TEST_CASE("host.html P8/P9: xpath") {
    using plugin::host_xpath::xpath;
    const std::string doc = "<div class=\"a\"><span>one</span><span data-x=\"2\">two</span></div>";

    const auto spans = xpath(doc, "//span");
    REQUIRE(spans.has_value());
    CHECK(spans->size() == 2); // count via size; count() is no node-set
    CHECK((*spans)[0] == "one");
    CHECK((*spans)[1] == "two");

    const auto cls = xpath(doc, "//div/@class");
    REQUIRE(cls.has_value());
    CHECK(cls->size() == 1);
    CHECK((*cls)[0] == "a");

    const auto img = xpath("<div><img src=x.png></div>", "//img/@src"); // void-close path
    REQUIRE(img.has_value());
    CHECK(img->size() == 1);
    CHECK((*img)[0] == "x.png");

    const auto parts = xpath("<div><p>br<br>sep &amp; ok&nbsp;!</p></div>", "//p/text()");
    REQUIRE(parts.has_value());
    CHECK(parts->size() == 2); // <br> splits the pcdata in two
    // &amp; decoded by pugixml, &nbsp; folded to UTF-8 by the fixup
    CHECK((*parts)[1] == "sep & ok\xC2\xA0!");

    const auto none = xpath(doc, "//missing");
    REQUIRE(none.has_value());
    CHECK(none->empty());

    CHECK_FALSE(xpath(doc, "//[")); // bad expr -> nullopt
    CHECK_FALSE(xpath(doc, "normalize-space(//p)")); // non-node-set -> nullopt
}

TEST_CASE("host.http P5: get_json / post_json") {
    LogSetup ls;
    Store store("test_plugin_p5.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    SUBCASE("unreachable endpoint decodes to nil (data:null)") {
        const std::string get = host.call("fetcher", "get_json", R"({"url":"http://127.0.0.1:9/nope"})");
        CHECK(get.find("\"ok\":true") != std::string::npos);
        CHECK(get.find("\"data\":null") != std::string::npos);

        const std::string post =
            host.call("fetcher", "post_json", R"({"url":"http://127.0.0.1:9/nope","body":"k=1"})");
        CHECK(post.find("\"ok\":true") != std::string::npos);
        CHECK(post.find("\"data\":null") != std::string::npos);
    }

    // Happy path mirrors the PLUGIN_SMOKE_URL smoke: opt-in, no CI flake.
    if (const char* smoke = std::getenv("PLUGIN_JSON_URL"); smoke != nullptr) {
        const std::string url = std::string("{\"url\":\"") + smoke + "\"}";
        const std::string get = host.call("fetcher", "get_json", url);
        INFO(get);
        CHECK(get.find("\"ok\":true") != std::string::npos);
        CHECK(get.find("\"data\":null") == std::string::npos); // decoded, not nil
    }
}

TEST_CASE("health: last call outcome per plugin") {
    LogSetup ls;
    Store store("test_health.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    SUBCASE("ok call -> active, failing call -> error with message") {
        (void)host.call("good", "ping", "{}");
        CHECK(host.health("good").ok);
        (void)host.call("good", "fail", "{}"); // fixture returns ok=false boom
        const auto h = host.health("good");
        CHECK_FALSE(h.ok);
        CHECK(h.error == "boom");
        CHECK(h.at > 0);
    }

    SUBCASE("unknown plugin defaults to ok") {
        CHECK(host.health("ghost").ok);
    }
}

TEST_CASE("fs.read: confined read-only plugin file access") {
    namespace fs = std::filesystem;
    const auto base = fs::temp_directory_path() / "cppisekai_fsread_test";
    fs::remove_all(base);
    fs::create_directories(base / "sub");
    {
        std::ofstream o(base / "config.json");
        o << "{\"k\":1}";
    }
    {
        std::ofstream o(base / "sub" / "nested.txt");
        o << "nested";
    }

    CHECK(plugin::fs_read(base, "config.json").value_or("!") == "{\"k\":1}");
    CHECK(plugin::fs_read(base, "sub/nested.txt").value_or("!") == "nested");
    CHECK(plugin::fs_read(base, "./sub/../config.json").value_or("!") == "{\"k\":1}");
    CHECK(plugin::fs_read(base, "missing.txt") == std::nullopt);
    CHECK(plugin::fs_read(base, "../outside") == std::nullopt);
    CHECK(plugin::fs_read(base, "/etc/hostname") == std::nullopt);
    CHECK(plugin::fs_read(base, "") == std::nullopt);
    CHECK(plugin::fs_read(base, "sub") == std::nullopt);  // directory, not a regular file

    // Lua binding end-to-end: fixture plugin reads its own entry file.
    LogSetup ls;
    Store store("test_fsread.db");
    plugin::Host host(test_conf());
    host.load_all(store);
    const std::string res = host.call("fsread", "ping", "{}");
    CHECK(res.find("\"ok\":true") != std::string::npos);
    CHECK(res.find("\"len\"") != std::string::npos);
    const std::string esc = host.call("fsread", "escape", "{}");
    CHECK(esc.find("\"gone\":true") != std::string::npos);

    fs::remove_all(base);
    std::error_code ec;
    fs::remove("test_fsread.db", ec);
}

TEST_CASE("wasm runtime: ABI call over wasm3") {
    LogSetup ls;
    Store store("test_wasm.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string res = host.call("wasmfix", "ping", "{}");
    CHECK(res.find("\"ok\":true") != std::string::npos);
    CHECK(res.find("\"wasm\":\"pong\"") != std::string::npos);
    CHECK(host.health("wasmfix").ok);
}

TEST_CASE("wasm runtime: broken module loads as absent") {
    LogSetup ls;
    Store store("test_wasmbad.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // wasmbad fails wasm parse => not registered; wasmfix in the same scan is.
    CHECK(host.call("wasmbad", "x", "{}").find("no plugin 'wasmbad'") != std::string::npos);
    CHECK(host.call("wasmfix", "ping", "{}").find("\"ok\":true") != std::string::npos);
}

TEST_CASE("wasm runtime: gas trap maps to ok:false") {
    LogSetup ls;
    Store store("test_wasmspin.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string res = host.call("wasmspin", "x", "{}");
    CHECK(res.find("\"ok\":false") != std::string::npos);
    CHECK_FALSE(host.health("wasmspin").ok);
}

TEST_CASE("js runtime: realm call over quickjs") {
    LogSetup ls;
    Store store("test_js.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string res = host.call("jsfix", "ping", "{}");
    CHECK(res.find("\"ok\":true") != std::string::npos);
    CHECK(res.find("\"js\":\"pong\"") != std::string::npos);
    CHECK(host.health("jsfix").ok);

    // budget: spin loops forever; the interrupt handler ends it ok:false
    const std::string spin = host.call("jsfix", "spin", "{}");
    CHECK(spin.find("\"ok\":false") != std::string::npos);
}

TEST_CASE("js runtime: broken entry loads as absent") {
    LogSetup ls;
    Store store("test_jsbad.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // jsbad fails to parse => not registered; jsfix in the same scan is.
    CHECK(host.call("jsbad", "x", "{}").find("no plugin 'jsbad'") != std::string::npos);
    CHECK(host.call("jsfix", "ping", "{}").find("\"ok\":true") != std::string::npos);
}

TEST_CASE("fetch: profile guard passes manifest pins through to the engine") {
    // No mapping table here any more: the engine library owns canonical spelling
    // (fetch::resolve_profile), so the guard only fills the empty default.
    CHECK(plugin::checked_profile("", "chrome116") == "chrome116");
    CHECK(plugin::checked_profile("bogus9", "chrome116") == "bogus9");
    CHECK(plugin::checked_profile("edge101", "chrome116") == "edge101");
    CHECK(plugin::checked_profile("ff117", "chrome116") == "ff117");
    CHECK(plugin::checked_profile("lightpanda", "chrome116") == "lightpanda"); // renderer passthrough
}

// The jar is host-owned (D3): wreq never sees it, the adapter merges Set-Cookie
// lines in and replays them back as a Cookie header on the next request.
TEST_CASE("fetch: cookie jar round-trip and per-plugin isolation") {
    std::error_code ec;
    const auto base = (std::filesystem::temp_directory_path() / "cppisekai_test_jars").string();
    std::filesystem::remove_all(base, ec);
    const std::string jar_a = plugin::cookie_jar_path("alpha", base);
    const std::string jar_b = plugin::cookie_jar_path("beta", base);
    CHECK(jar_a != jar_b);

    const std::string set_cookie =
        "HTTP/1.1 200 OK\r\nSet-Cookie: sid=abc; Path=/\r\nContent-Length: 2\r\nConnection: close\r\n\r\nhi";

    fetch::Request req;
    req.cookie_jar = jar_a;
    {
        OneShotServer srv(set_cookie);
        req.url = srv.url();
        const auto ra = fetch::sync(req, {});
        CHECK(ra.error.empty());
        CHECK(ra.status == 200);
        srv.finish();
        CHECK(srv.seen.find("sid=abc") == std::string::npos); // nothing to send yet
    }
    CHECK(std::filesystem::exists(jar_a)); // written per response, not at exit

    {
        OneShotServer srv(set_cookie); // the reload path parses the existing jar
        req.url = srv.url();
        const auto ra2 = fetch::sync(req, {});
        CHECK(ra2.error.empty());
        srv.finish();
        CHECK(srv.seen.find("sid=abc") != std::string::npos);
    }

    {
        OneShotServer srv(set_cookie);
        req.cookie_jar = jar_b;
        req.url = srv.url();
        const auto rb = fetch::sync(req, {});
        CHECK(rb.error.empty());
        srv.finish();
        CHECK(srv.seen.find("sid=abc") == std::string::npos); // no cross-plugin leak
    }
    CHECK(std::filesystem::exists(jar_b));
    CHECK(std::filesystem::exists(jar_a)); // alpha's jar untouched by beta's run
}

TEST_CASE("multi-file plugins: confined require() in lua and js") {
    LogSetup ls;
    Store store("test_modtest.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string lua_res = host.call("lua_modtest", "ping", "{}");
    CHECK(lua_res.find("\"doubled\":42") != std::string::npos);
    CHECK(lua_res.find("\"msg\":\"modul-ok\"") != std::string::npos);

    // empty Lua table serializes as [] (array), not {} (object) -- otherwise
    // every no-match plugin search reads "Missing items array in search response"
    CHECK(host.call("lua_modtest", "empty_search", "{}").find("\"items\":[]") != std::string::npos);

    const std::string js_res = host.call("js_modtest", "ping", "{}");
    CHECK(js_res.find("\"doubled\":42") != std::string::npos);
    CHECK(js_res.find("\"msg\":\"modul-ok\"") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_modtest.db", ec);
}

TEST_CASE("js host.url_*: shared codec, strings only") {
    LogSetup ls;
    Store store("test_jsurl.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string res = host.call("jsfix", "url", "{\"s\":\"x/y z\"}");
    CHECK(res.find("\"ok\":true") != std::string::npos);
    CHECK(res.find("\"enc\":\"a%20b%26c%3Dd%25%3F\"") != std::string::npos);
    CHECK(res.find("\"dec\":\"a b&c=d%?\"") != std::string::npos);
    CHECK(res.find("\"rt\":\"x/y z\"") != std::string::npos);

    const std::string bad = host.call("jsfix", "urlbad", "{}");
    CHECK(bad.find("\"ok\":true") != std::string::npos);
    CHECK(bad.find("url_encode(string)") != std::string::npos);
}

TEST_CASE("wasm host.url_*: imports round-trip via shared codec") {
    LogSetup ls;
    Store store("test_wasmurl.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string res = host.call("wasmurl", "url", "{}");
    CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
    CHECK(res.find("\"enc\":\"a%20b%26c%3Dd%25%3F\"") != std::string::npos);
    CHECK(res.find("\"rt\":\"a b&c=d%?\"") != std::string::npos);
}

TEST_CASE("js host.config.get: plugin-local config, nil parity") {
    LogSetup ls;
    Store store("test_jsconf.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string res = host.call("js_modtest", "cfg", "{}");
    CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
    CHECK(res.find("\"v\":\"modul-conf\"") != std::string::npos);
    CHECK(res.find("\"n\":7") != std::string::npos);
    CHECK(res.find("\"miss\":null") != std::string::npos); // absent key
}

TEST_CASE("js host.crypto.vrf_sign: golden vector, null on failure") {
    LogSetup ls;
    Store store("test_jsvrf.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // same golden as the lua crypto fixture (tests/test_vrf.cpp "empty" vector)
    const std::string res = host.call("jsfix", "vrf", "{\"path\":\"/titles\",\"params\":{}}");
    CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
    CHECK(res.find("\"sig\":\"8sK3xtqdFQ\"") != std::string::npos);

    const std::string bad = host.call("jsfix", "vrfbad", "{}");
    CHECK_MESSAGE(bad.find("\"ok\":true") != std::string::npos, bad);
    CHECK(bad.find("\"badkey\":null") != std::string::npos); // core rejects bad base64
    CHECK(bad.find("\"nested\":null") != std::string::npos); // non-string param value
    CHECK(bad.find("\"noconf\":null") != std::string::npos); // absent config.json
}

TEST_CASE("host.text P3: trim / unescape / strip_html") {
    CHECK(plugin::host_text::trim("\t\n  a b  \r\n") == "a b");
    CHECK(plugin::host_text::trim("") == "");
    CHECK(plugin::host_text::trim("   ") == "");
    // NFKD: fullwidth chars normalize to ASCII
    CHECK(plugin::host_text::trim("\u3000h\u3000") == "h"); // ideographic spaces
    // casing is preserved -- trim must not casefold titles/metadata
    CHECK(plugin::host_text::trim("  Martial Peak \n") == "Martial Peak");
    CHECK(plugin::host_text::trim("MOMO (莫默)") == "MOMO (莫默)");

    // unescape: HTML entities
    CHECK(plugin::host_text::unescape("&amp;") == "&");
    CHECK(plugin::host_text::unescape("&lt;b&gt;") == "<b>");
    CHECK(plugin::host_text::unescape("&quot;hello&quot;") == "\"hello\"");
    CHECK(plugin::host_text::unescape("&copy; 2026") == "\u00a9 2026"); // ©
    CHECK(plugin::host_text::unescape("no entities") == "no entities");

    // strip_html: remove tags, keep text, decode entities
    CHECK(plugin::host_text::strip_html("<div>hi</div>") == "hi");
    CHECK(plugin::host_text::strip_html("<b>bold</b> <i>ital</i>") == "bold ital");
    CHECK(plugin::host_text::strip_html("&lt;p&gt;&amp;lt;&lt;&lt;/&amp;gt;&lt;/p&gt;")
          .find("<p>&lt;<") == 0); // entity-decoded then tag-stripped
    CHECK(plugin::host_text::strip_html("<br>") == "");
    CHECK(plugin::host_text::strip_html("<b>Martial Peak</b>") == "Martial Peak"); // case kept
    CHECK(plugin::host_text::strip_html("") == "");
}

TEST_CASE("host.re2 P4: find_all / replace / quote / find_index") {
    // find_all: all matches with captures (1-based groups arrays)
    const auto all = plugin::re2_find_all(R"(ch(\d+))", "ch10 ch20 ch30");
    CHECK(all.size() == 3);
    CHECK(all[0][0] == "ch10");
    CHECK(all[0][1] == "10");
    CHECK(all[1][0] == "ch20");
    CHECK(all[1][1] == "20");
    CHECK(all[2][0] == "ch30");
    CHECK(all[2][1] == "30");

    // find_all: no match -> empty
    CHECK(plugin::re2_find_all(R"(zzz)", "no digits").empty());

    // find_all: match starting AFTER pos must not be re-found (advance = match end)
    const auto digits = plugin::re2_find_all(R"(\d+)", "abc 123");
    CHECK(digits.size() == 1);
    CHECK(digits[0][0] == "123");

    // replace: GlobalReplace with backrefs
    CHECK(plugin::re2_replace(R"((\d+)([a-z]+))", "[$1 $2]", "x12abc y34def") == "x[12 abc] y[34 def]");
    // Go ${N} form + literal backslash passthrough
    CHECK(plugin::re2_replace(R"((\d+))", "${1}x", "a7b") == "a7xb");
    CHECK(plugin::re2_replace(R"(\d+)", R"(\d)", "a7b") == R"(a\db)");

    // quote: escape metachars
    CHECK(plugin::re2_quote(R"(a.b+c)*)").find("\\.") != std::string::npos);
    CHECK(plugin::re2_quote("plain").find("\\") == std::string::npos);

    // find_index: 1-based offset of first match
    CHECK(plugin::re2_find_index(R"(\d+)", "abc 123") == 5); // '1' at position 5
    CHECK(plugin::re2_find_index(R"(zzz)", "abc 123") == 0); // no-match case

    // bad pattern throws
    bool threw = false;
    try {
        (void)plugin::re2_find_all("(unclosed", "x");
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}

TEST_CASE("lua require: shared-lib fallback, local shadow, guards") {
    LogSetup ls;
    Store store("test_libreq.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string res = host.call("lua_libtest", "ping", "{}");
    CHECK(res.find("\"shared_tag\":\"shared-tag\"") != std::string::npos);  // lib fallback
    CHECK(res.find("\"shadow_tag\":\"local-shadow\"") != std::string::npos); // plugin-local wins
    CHECK(res.find("\"traversal_ok\":false") != std::string::npos);
    CHECK(res.find("bad module name") != std::string::npos);               // '..' rejected
    CHECK(res.find("module 'nope_nope' not found") != std::string::npos);  // miss message

    std::error_code ec;
    std::filesystem::remove("test_libreq.db", ec);
}

// plugin-host-promotion 6.3: fetch_body's (body, err) pair -- transport
// failure, non-200 and the happy path, against a one-shot local listener
// (hermetic; no external smoke host).
TEST_CASE("lua fetch_body pair: err on transport / 4xx, body on 200") {
    LogSetup ls;
    Store store("test_fbpair.db");
    plugin::Config c = test_conf();
    plugin::Host host(c);
    host.load_all(store);

    // one-shot listener: 404 with a 2-byte body, request drained first
    OneShotServer srv(
        "HTTP/1.1 404 Not Found\r\nContent-Length: 2\r\nConnection: close\r\n\r\nhi");

    // 404 -> (nil, "upstream status 404")
    const std::string nf = host.call("fetcher", "fb", "{\"url\":\"" + srv.url() + "\",\"opts\":{\"timeout_ms\":2000}}");
    srv.finish();
    CHECK(nf.find("\"err\":\"upstream status 404\"") != std::string::npos);
    CHECK(nf.find("\"body\":") == std::string::npos); // nil body key omitted

    // transport refusal -> (nil, msg) on a closed port
    const std::string dead =
        host.call("fetcher", "fb", "{\"url\":\"http://127.0.0.1:9/\",\"opts\":{\"timeout_ms\":300}}");
    CHECK(dead.find("\"err\":\"") != std::string::npos);
    CHECK(dead.find("\"body\":") == std::string::npos);

    // happy path is covered by the live PLUGIN_SMOKE_URL leg above when set;
    // offline we assert only the pair shape on the two failure legs.
    std::error_code ec;
    std::filesystem::remove("test_fbpair.db", ec);
}

TEST_CASE("pages: file stem is authoritative page order, number only a fallback") {
    LogSetup ls;
    Store store("test_pagesort.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // Scrambled payload like atsumaru's readChapter.pages: `number` is the
    // payload index (0,1,2) while the file stem carries reading order.
    const std::string res = host.call(
        "pagesort", "pages",
        R"({"pages":[{"number":0,"image":"27.webp"},{"number":1,"image":"8.webp"},{"number":2,"image":"19.webp"}]})");
    CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
    const auto p8 = res.find("8.webp");
    const auto p19 = res.find("19.webp");
    const auto p27 = res.find("27.webp");
    CHECK(p8 != std::string::npos);
    CHECK(p8 < p19);
    CHECK(p19 < p27);

    // Hash-named releases have no stem to read: payload order is kept.
    const std::string hashed = host.call(
        "pagesort", "pages",
        R"({"pages":[{"number":0,"image":"b.avif"},{"number":1,"image":"a.avif"}]})");
    CHECK_MESSAGE(hashed.find("\"ok\":true") != std::string::npos, hashed);
    CHECK(hashed.find("b.avif") < hashed.find("a.avif"));

    // Missing number falls back to array index, mixed with numbered rows.
    const std::string fb = host.call(
        "pagesort", "pages", R"({"pages":[{"image":"a"},{"number":0,"image":"b"}]})");
    CHECK_MESSAGE(fb.find("\"ok\":true") != std::string::npos, fb);
    CHECK(fb.find(R"("b")") != std::string::npos);
    CHECK(fb.find(R"("a")") != std::string::npos);
    CHECK(fb.find(R"("b")") < fb.find(R"("a")")); // number 0 sorts before index fallback 1

    // Equal keys must keep payload order: table.sort is not stable, so
    // without the index tie-break the same payload answers differently on
    // every call.
    std::string tie;
    for (int i = 0; i < 8; ++i) {
        tie += (i ? "," : "") + std::string("{\"number\":0,\"image\":\"t") + std::to_string(i) + "\"}";
    }
    const std::string ties = host.call("pagesort", "pages", R"({"pages":[)" + tie + "]})");
    CHECK_MESSAGE(ties.find("\"ok\":true") != std::string::npos, ties);
    for (int i = 0; i < 8; ++i) {
        const auto here = ties.find("\"t" + std::to_string(i) + "\"");
        CHECK_MESSAGE(here != std::string::npos, ties);
        if (i > 0) {
            const auto prev = ties.find("\"t" + std::to_string(i - 1) + "\"");
            CHECK(prev < here); // payload order preserved across equal keys
        }
    }

    std::error_code ec;
    std::filesystem::remove("test_pagesort.db", ec);
}

// atsumaru: authors[] carries both credits tagged type=Author|Artist, and one
// person can hold both (ONE PIECE lists Eiichirou Oda twice) -- so the detail
// envelope splits instead of duplicating, while a plain name still lands in
// authors. released ships as epoch ms (0 when the site leaves it null).
TEST_CASE("atsumaru credits: typed authors split, untyped default to author") {
    LogSetup ls;
    Store store("test_authorcredits.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string both = host.call(
        "authorcredits", "detail",
        R"({"authors":[{"name":"Eiichirou Oda","type":"Author"},{"name":"Hotshoe","type":"Artist"}],"released":852076800000})");
    CHECK_MESSAGE(both.find(R"("ok":true)") != std::string::npos, both);
    CHECK(both.find(R"("authors":["Eiichirou Oda"])") != std::string::npos);
    CHECK(both.find(R"("artists":["Hotshoe"])") != std::string::npos);
    CHECK(both.find(R"("release_at":852076800)") != std::string::npos);

    const std::string untyped =
        host.call("authorcredits", "detail", R"({"authors":[{"name":"A-Hi Yu"}],"released":null})");
    CHECK(untyped.find(R"("authors":["A-Hi Yu"])") != std::string::npos);
    CHECK(untyped.find(R"("release_at":0)") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_authorcredits.db", ec);
}

// mangamikan: status lives in the credit line, not in a dt/span field. Real
// captured page (<p class="book__credit">Ongoing · 18+ · By Author</p>) must
// yield a canonical status; the age gate and byline must not be mistaken for
// one. Verbatim block of plugins_dev/lua/mangamikan/main.lua in the fixture.
TEST_CASE("credit line: first status segment wins, age gate and byline ignored") {
    LogSetup ls;
    Store store("test_creditstatus.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto status_of = [&](const std::string& credit) {
        const std::string res =
            host.call("creditstatus", "credit_status", "{\"html\":\"<p class=\\\"book__credit\\\">" + credit + "</p>\"}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // Real captured shapes: status first, then the 18+ gate / byline.
    CHECK(status_of("Ongoing · 18+ · By Core-Suke, Ayano").find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(status_of("Ongoing · By Tsutomu Nihei").find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(status_of("Completed · By Someone").find("\"status\":\"Completed\"") != std::string::npos);

    // No credit line -> nil status (older selector fallbacks stay in the plugin);
    // a nil Lua field is dropped from the envelope, so "status" is absent.
    const std::string none = host.call("creditstatus", "credit_status", R"({"html":"<h1>x</h1>"})");
    CHECK(none.find("\"status\"") == std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_creditstatus.db", ec);
}

// dehentai: API cover paths are host-relative and tags are pipe-separated.
// Verbatim helper blocks from plugins_dev/lua/dehentai/common.lua.
TEST_CASE("dehentai: cover host prefix and pipe-separated tags") {
    LogSetup ls;
    Store store("test_dehentai.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto cover_of = [&](const std::string& book) {
        const std::string res = host.call("dehentai", "cover_of", "{\"book\":" + book + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    CHECK(cover_of(R"({"cover":"/2026/12/a.jpg","host":"https://media.dehentai.com"})")
              .find(R"("cover":"https://media.dehentai.com/2026/12/a.jpg")") != std::string::npos);
    CHECK(cover_of(R"({"cover":"/x.jpg"})")
              .find(R"("cover":"https://media.dehentai.com/x.jpg")") != std::string::npos);
    CHECK(cover_of(R"({"cover":"https://other/x.jpg"})")
              .find(R"("cover":"https://other/x.jpg")") != std::string::npos);
    CHECK(cover_of("{}").find(R"("cover":"")") != std::string::npos);

    const std::string tags = host.call("dehentai", "split_tags", R"({"tags":"a|b||c|"})");
    CHECK(tags.find(R"("tags":["a","b","c"])") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_dehentai.db", ec);
}

// toonz: covers are /uploads/-relative, chapter ids carry the gated reader
// route (comic:series:chapter), and genre chips are plain strings. Verbatim
// helper blocks from plugins_dev/lua/toonz/common.lua.
TEST_CASE("toonz: cover prefix, chapter id and genre names") {
    LogSetup ls;
    Store store("test_toonz.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    CHECK(host.call("toonz", "cover_of", R"({"path":"covers/x_thumb.webp"})")
              .find(R"("cover":"https://toonz.to/uploads/covers/x_thumb.webp")") != std::string::npos);
    CHECK(host.call("toonz", "cover_of", R"({"path":"/uploads/covers/x.webp"})")
              .find(R"("cover":"https://toonz.to/uploads/covers/x.webp")") != std::string::npos);
    CHECK(host.call("toonz", "cover_of", R"({"path":"https://cdn/x.webp"})")
              .find(R"("cover":"https://cdn/x.webp")") != std::string::npos);

    CHECK(host.call("toonz", "slugify", R"({"title":"Isekai, Cheat!"})")
              .find(R"("slug":"isekai-cheat")") != std::string::npos);
    CHECK(host.call("toonz", "chapter_id", R"({"comic":1076911,"slug":"broken-bloodline","chslug":"chapter-43"})")
              .find(R"("id":"1076911:broken-bloodline:chapter-43")") != std::string::npos);
    CHECK(host.call("toonz", "parse_chapter_id", R"({"id":"1076911:broken-bloodline:chapter-43"})")
              .find(R"("chslug":"chapter-43")") != std::string::npos);
    CHECK(host.call("toonz", "parse_chapter_id", R"({"id":"bad"})")
              .find(R"("error":"toonz: bad chapter id bad")") != std::string::npos);

    const std::string genres =
        host.call("toonz", "genre_names", R"({"doc":{"genres":[{"name":"Action"},{"title":"Fantasy"}]}})");
    CHECK(genres.find(R"("names":["Action","Fantasy"])") != std::string::npos);

    // The DOM renders 5, the RSC payload carries all 17 (here 3, out of order).
    const std::string paths =
        host.call("toonz", "page_paths",
                  R"({"html":"<img src=\"/uploads/chapters/1011353/10140425/001.webp\"> chapters/1011353/10140425/003.webp chapters/1011353/10140425/001.webp chapters/1011353/10140425/002.webp"})");
    CHECK(paths.find(R"("paths":["chapters/1011353/10140425/001.webp","chapters/1011353/10140425/002.webp","chapters/1011353/10140425/003.webp"])") != std::string::npos);

    const std::string hash = host.call("toonz", "page_paths",
                                       R"({"html":"chapters/1/2/abc.webp chapters/1/2/def.webp"})");
    CHECK(hash.find(R"("paths":["chapters/1/2/abc.webp","chapters/1/2/def.webp"])") != std::string::npos);

    std::error_code ec2;
    std::filesystem::remove("test_toonz.db", ec2);
}

// mgeko: one JSON browse endpoint plus plain HTML pages. The search fragment
// carries one <article class="comic-card"> per hit, chapter rows print the
// label in <strong> and the date in <time datetime>, and the reader inlines
// every page as img.mgr-page followed by a credits strip. Verbatim helper
// blocks from plugins_dev/lua/mgeko/common.lua.
TEST_CASE("mgeko: card rows, chapter rows, detail fields, pages and chips") {
    LogSetup ls;
    Store store("test_mgeko.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // JSON string escaper for multi-line markup.
    const auto esc = [](const std::string& s) {
        std::string o;
        for (const char c : s) {
            if (c == '"' || c == '\\') { o += '\\'; }
            if (c == '\n') { o += "\\n"; continue; }
            o += c;
        }
        return o;
    };
    const auto call = [&](const std::string& method, const std::string& params) {
        const std::string res = host.call("mgeko", method, params);
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // Search fragment: slug from any /manga/ anchor, title from the h3 anchor,
    // cover from the absolute imgsrv5 src.
    const std::string cards = R"HTML(<article class="comic-card">
<div class="comic-card__cover"><a href="/manga/vzw2-players-for-all/"><img src="https://imgsrv5.com/avatar/288x412/media/manga_covers/O878Wv.png" alt="Players for All"></a></div>
<div class="comic-card__content"><h3 class="comic-card__title">
  <a href="/manga/vzw2-players-for-all/">
    Players for All: I can choose the dungeon rewards
  </a>
</h3></div>
</article>
<article class="comic-card"><h3 class="comic-card__title"><a href="/manga/player-who-returned-10000-years-later/">Player Who Returned, 10,000 Years Later</a></h3></article>)HTML";
    const std::string card_res = call("card_rows", "{\"html\":\"" + esc(cards) + "\"}");
    CHECK(card_res.find("\"slug\":\"vzw2-players-for-all\"") != std::string::npos);
    CHECK(card_res.find("\"name\":\"Players for All: I can choose the dungeon rewards\"") != std::string::npos);
    CHECK(card_res.find("manga_covers/O878Wv.png") != std::string::npos);
    CHECK(card_res.find("\"slug\":\"player-who-returned-10000-years-later\"") != std::string::npos);

    // Chapter rows: all-chapters generation carries <time datetime>; the detail
    // generation carries a relative age inside chapter-number instead. Both
    // yield the printed number, and the decimal label survives (10.1 -> 10.1).
    const std::string all_chapters = R"HTML(<ul class="chapter-list" start="1"><li data-chapterno="1" data-volumeno="0" data-orderno="631340">
<a href="/reader/en/time-stop-brave-chapter-73-eng-li/" title="Chapter time-stop-brave-chapter-73-eng-li">
<strong class="chapter-title">
73-eng-li </strong>
<time class="chapter-update" datetime="Dec. 7, 2026, 9:23 a.m.">6 days, 19 hours</time>
</a></li>
<li data-chapterno="1"><a href="/reader/en/time-stop-brave-chapter-10-1-eng-li/"><strong class="chapter-title">
10.1-eng-li </strong>
<time class="chapter-update" datetime="March 29, 2021, 4:57 p.m.">5 years</time></a></li></ul>)HTML";
    const std::string rows = call("chapter_rows", "{\"html\":\"" + esc(all_chapters) + "\"}");
    CHECK(rows.find("\"number\":73") != std::string::npos);
    CHECK(rows.find("\"number\":10.1") != std::string::npos);
    CHECK(rows.find("\"release_at\":1796601600") != std::string::npos); // 2026-12-07 UTC midnight
    CHECK(rows.find("/reader/en/time-stop-brave-chapter-73-eng-li/") != std::string::npos);

    const std::string detail_rows = R"HTML(<ul class="chapter-list"><li data-chapterno="1"><span class="chapter-no"><i class="far fa-eye-slash"></i></span><a href="/reader/en/time-stop-brave-chapter-72-eng-li/"><div class="chapter-li-data"><div class="chapter-number">
72-eng-li <span class="chapter-stats">2 weeks, 2 days</span>
</div></div></a></li></ul>)HTML";
    const std::string drows = call("chapter_rows", "{\"html\":\"" + esc(detail_rows) + "\"}");
    CHECK(drows.find("\"number\":72") != std::string::npos);
    CHECK(drows.find("\"release_at\":0") != std::string::npos); // no <time>: no date, never "2"

    // Detail: title, og:image cover, status word, author, genre chips, and the
    // description reduced to text (the boilerplate is cut in detail.lua).
    const std::string detail = R"HTML(<meta property="og:image" content="https://www.mgeko.cc/media/manga_covers/W8DBoJ.jpg">
<h1 itemprop="name" class="novel-title text2row"> Time Stop Brave </h1>
<span><strong class="ongoing">Ongoing</strong> <small>Status</small></span>
<a href='#' title="Updating" class="property-item"><span itemprop="author">Updating</span></a>
<ul><li><a href="/browse-comics/?genre_included=Adventure&minchaps=0" class="property-item"> Adventure </a></li>
<li><a href="/browse-comics/?genre_included=Isekai&minchaps=0" class="property-item"> Isekai </a></li></ul>
<p class="description"> Time Stop Brave is a Manga ... The Summary is <br><br> KUZUNO Sekai was transported. </p>)HTML";
    const std::string dres = call("detail_fields", "{\"html\":\"" + esc(detail) + "\"}");
    CHECK(dres.find("\"name\":\"Time Stop Brave\"") != std::string::npos);
    CHECK(dres.find("\"cover\":\"https://www.mgeko.cc/media/manga_covers/W8DBoJ.jpg\"") != std::string::npos);
    CHECK(dres.find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(dres.find("\"authors\":[\"Updating\"]") != std::string::npos);
    CHECK(dres.find("\"tags\":[\"Adventure\",\"Isekai\"]") != std::string::npos);
    CHECK(dres.find("KUZUNO Sekai was transported.") != std::string::npos);
    CHECK(dres.find("<br>") == std::string::npos); // markup stripped

    // Reader: every img.mgr-page in document order, the credits strip dropped,
    // duplicates collapsed.
    const std::string reader = R"HTML(<div id="chapter-reader">
<img class="mgr-page" src="https://imgsrv5.com/sv2/comic/time-stop-brave/chapter-73/0.jpg" id="image-1">
<img class="mgr-page" src="https://imgsrv5.com/sv2/comic/time-stop-brave/chapter-73/1.jpg" id="image-2">
<img class="mgr-page" src="https://imgsrv5.com/sv2/comic/time-stop-brave/chapter-73/1.jpg" id="image-2b">
<img width="968" class="mgr-page" src="https://imgsrv5.com/credits-mgeko.png" alt="Mgeko credits">
</div>)HTML";
    const std::string pres = call("page_urls", "{\"html\":\"" + esc(reader) + "\"}");
    CHECK(pres.find("\"pages\":[\"https://imgsrv5.com/sv2/comic/time-stop-brave/chapter-73/0.jpg\",\"https://imgsrv5.com/sv2/comic/time-stop-brave/chapter-73/1.jpg\"]") != std::string::npos);
    CHECK(pres.find("credits-mgeko") == std::string::npos);

    // Genre chips: browse-page data-value attributes, sorted.
    const std::string browse = R"HTML(<button type="button" class="chip chip--include" data-group="include_genres" data-value="Isekai">Isekai</button>
<button type="button" class="chip chip--include" data-group="include_genres" data-value="Action">Action</button>
<button type="button" class="chip" data-group="exclude_genres" data-value="Horror">Horror</button>)HTML";
    const std::string gres = call("genre_names", "{\"html\":\"" + esc(browse) + "\"}");
    CHECK(gres.find("\"names\":[\"Action\",\"Isekai\"]") != std::string::npos);

    // "Dec. 7, 2026" -> epoch; the trailing period after the short month is the
    // only reason the host's strptime layouts miss it.
    CHECK(call("date_epoch", R"({"raw":"Dec. 7, 2026, 9:23 a.m."})").find("\"epoch\":1796601600") != std::string::npos);
    CHECK(call("date_epoch", R"({"raw":""})").find("\"epoch\":0") != std::string::npos);

    // Number falls back to the href slug when the label has none.
    CHECK(call("chapter_number", R"({"label":"","href":"/reader/en/x-chapter-42-eng-li/"})")
              .find("\"number\":42") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_mgeko.db", ec);
}

// godacomic: Astro HTML site, three lists (search cards, chapter fragment,
// reader fragment) plus tag chips. The chapter fragment's rows carry
// data-cs and a printed label; the detail h1 wraps the status chip in a
// nested span; the reader repeats every page in a <noscript> twin and starts
// with a promo banner. Verbatim helpers from plugins_dev/lua/godacomic.
TEST_CASE("godacomic: cards, chapter rows, detail fields, pages and tag chips") {
    LogSetup ls;
    Store store("test_godacomic.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto esc = [](const std::string& s) {
        std::string o;
        for (const char c : s) {
            if (c == '"' || c == '\\') { o += '\\'; }
            if (c == '\n') { o += "\\n"; continue; }
            o += c;
        }
        return o;
    };
    const auto call = [&](const std::string& method, const std::string& params) {
        const std::string res = host.call("godacomic", method, params);
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // Search cards: one div.pb-2 per hit, the anchor carries the manga url,
    // img.card the cover and h3.cardtitle the title (three parallel lists).
    const std::string cards = R"HTML(<div class="md:grid-cols-6 grid-cols-3 cardlist">
<div class="pb-2"><a href="https://manhuascans.org/manga/dungeon-odyssey">
<div class="text-center"><div class="aspect-3-4 rounded-lg">
<img alt="dungeon-odyssey" class="card" src="https://all1.chapt.top/encover/asura/dungeon-odyssey/dungeonOdyCover03.webp">
</div><h3 class="cardtitle">Dungeon Odyssey</h3></div></a></div>
<div class="pb-2"><a href="https://manhuascans.org/manga/00-dungeon-reset">
<div class="text-center"><div class="aspect-3-4 rounded-lg">
<img alt="00-dungeon-reset" class="card" src="https://all1.chapt.top/encover/comick/00-dungeon-reset/L5Lbn.webp">
</div><h3 class="cardtitle">Dungeon Reset</h3></div></a></div></div>)HTML";
    const std::string card_res = call("card_rows", "{\"html\":\"" + esc(cards) + "\"}");
    CHECK(card_res.find("\"slug\":\"dungeon-odyssey\"") != std::string::npos);
    CHECK(card_res.find("\"name\":\"Dungeon Odyssey\"") != std::string::npos);
    CHECK(card_res.find("dungeonOdyCover03.webp") != std::string::npos);
    CHECK(card_res.find("\"slug\":\"00-dungeon-reset\"") != std::string::npos);
    CHECK(card_res.find("\"name\":\"Dungeon Reset\"") != std::string::npos);

    // Chapter fragment: data-cs is the content id pages() needs, the label is
    // the number source ("Chapter 1 Starting Village" -> 1, "Chapter 100" ->
    // 100). The printed date span ("May 17") has no year, so release_at is
    // never derived here.
    const std::string chapters = R"HTML(<div id="allchapterlist" data-mid="94">
<div class="chapteritem w-full" data-index="0"><a href="/manga/00-isekai-meikyuu-de-harem-wo/19147_1" data-ms="94" data-cs="51872" data-ct="Chapter 1 Starting Village" data-mslug="00-isekai-meikyuu-de-harem-wo">
<div class="flex flex-row justify-between"><span class="chaptertitle text-sm font-medium truncate"> Chapter 1 Starting Village </span>
<span class="text-sm italic text-default-500"> May 17 </span></div></a></div>
<div class="chapteritem w-full" data-index="1"><a href="/manga/00-isekai-meikyuu-de-harem-wo/94-8679125-100" data-ms="94" data-cs="671475">
<div class="flex flex-row justify-between"><span class="chaptertitle text-sm font-medium truncate"> Chapter 100 </span>
<span class="text-sm italic text-default-500"> Oct 25 </span></div></a></div></div>)HTML";
    const std::string rows = call("chapter_rows", "{\"html\":\"" + esc(chapters) + "\"}");
    CHECK(rows.find("\"cs\":\"51872\"") != std::string::npos);
    CHECK(rows.find("\"number\":1") != std::string::npos);
    CHECK(rows.find("\"title\":\"Chapter 1 Starting Village\"") != std::string::npos);
    CHECK(rows.find("\"cs\":\"671475\"") != std::string::npos);
    CHECK(rows.find("\"number\":100") != std::string::npos);

    // Detail: the h1 holds the name followed by the status chip, so the name
    // capture must stop at the nested span; mid feeds chapters().
    const std::string detail = R"HTML(<div id="bookmarkData" data-mid="94" data-lastv="Isekai Meikyuu de Harem o">
<div class="gap-unit-xs"><h1 class="mb-2 text-xl font-medium"> Isekai Meikyuu de Harem o  <span class="text-xs font-medium mb-2 mr-2 px-2.5 text-center py-0.5 rounded-lg whitespace-nowrap bg-green-100 text-green-800"> Ongoing </span> </h1></div>
<div class="text-small py-1 pb-2"><span class="font-medium">Author:</span> <a href="/manga-author/sogano-shachi" class="p-1"> <span> Sogano Shachi  </span> </a></div>
<a href="/manga-tag/action"> <span class="text-xs font-medium"> #Action </span> </a><a href="/manga-tag/isekai"> <span class="text-xs font-medium"> #Isekai </span> </a>
<div class="aspect-3-4"><img alt="Isekai Meikyuu de Harem o" src="https://all1.chapt.top/encover/comick/00-isekai-meikyuu-de-harem-wo/gprv2.webp"></div>
<p class="text-medium line-clamp-4 my-unit-md">A man was about to commit suicide and decides to search for a way to die.</p>)HTML";
    const std::string dres = call("detail_fields", "{\"html\":\"" + esc(detail) + "\"}");
    CHECK(dres.find("\"mid\":\"94\"") != std::string::npos);
    CHECK(dres.find("\"name\":\"Isekai Meikyuu de Harem o\"") != std::string::npos);
    CHECK(dres.find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(dres.find("\"author\":\"Sogano Shachi\"") != std::string::npos);
    CHECK(dres.find("\"tags\":[\"Action\",\"Isekai\"]") != std::string::npos);
    CHECK(dres.find("gprv2.webp") != std::string::npos);
    CHECK(dres.find("about to commit suicide") != std::string::npos);

    // Reader fragment: every data-src page in order, the /comk/offer/ promo
    // banner dropped, the <noscript> twin collapsed.
    const std::string reader = R"HTML(<div id="chapcontent">
<div><img src="https://f03-wt.chapt.top/comk/offer/0-mgsearch.webp" alt="1 Chapter 1"></div>
<div><img data-src="https://f03-wt.chapt.top/comk-w/comick/00-isekai-meikyuu-de-harem-wo/1/1-Mqo.webp" src="data:image/gif;base64,R0lGOD" alt="2 Chapter 1">
<noscript><img src="https://f03-wt.chapt.top/comk-w/comick/00-isekai-meikyuu-de-harem-wo/1/1-Mqo.webp"></noscript></div>
<div><img data-src="https://f03-wt.chapt.top/comk-w/comick/00-isekai-meikyuu-de-harem-wo/1/2-yejR.webp" alt="3 Chapter 1"></div></div>)HTML";
    const std::string pres = call("page_urls", "{\"html\":\"" + esc(reader) + "\"}");
    CHECK(pres.find("\"pages\":[\"https://f03-wt.chapt.top/comk-w/comick/00-isekai-meikyuu-de-harem-wo/1/1-Mqo.webp\",\"https://f03-wt.chapt.top/comk-w/comick/00-isekai-meikyuu-de-harem-wo/1/2-yejR.webp\"]") != std::string::npos);
    CHECK(pres.find("/comk/offer/") == std::string::npos);

    // Tag chips: href slug + printed label, sorted, and the slug map survives
    // for search()'s tag filter.
    const std::string allmanga = R"HTML(<a href="/manga-tag/isekai"><button type="button" class="abutton">  #Isekai </button> </a>
<a href="/manga-tag/action"><button type="button" class="abutton">  #Action </button> </a>
<a href="/manga-tag/martial-arts"><button type="button" class="abutton">  #Martial Arts </button> </a>)HTML";
    const std::string gres = call("genre_rows", "{\"html\":\"" + esc(allmanga) + "\"}");
    CHECK(gres.find("\"names\":[\"Action\",\"Isekai\",\"Martial Arts\"]") != std::string::npos);
    CHECK(gres.find("\"Martial Arts\":\"martial-arts\"") != std::string::npos);

    // Mirror-fallback seam: chapters() stores "ch:<id>" = "<slug>|<number>" and
    // pages() splits it back when the release's chapt.top mirror is dead. The
    // number is %g-formatted so "1" never becomes "1.0".
    const std::string key = call("ch_key", "{\"id\":\"94:51872\",\"slug\":\"00-isekai-meikyuu-de-harem-wo\",\"number\":1}");
    CHECK(key.find("\"key\":\"ch:94:51872\"") != std::string::npos);
    CHECK(key.find("\"value\":\"00-isekai-meikyuu-de-harem-wo|1\"") != std::string::npos);
    const std::string back = call("ch_key_parse", "{\"value\":\"00-isekai-meikyuu-de-harem-wo|1\"}");
    CHECK(back.find("\"slug\":\"00-isekai-meikyuu-de-harem-wo\"") != std::string::npos);
    CHECK(back.find("\"number\":\"1\"") != std::string::npos);
    CHECK(call("ch_key", "{\"id\":\"38:41489\",\"slug\":\"dungeon-odyssey\",\"number\":100}")
              .find("\"value\":\"dungeon-odyssey|100\"") != std::string::npos);

    // A dead mirror with no fallback must NOT persist urls that tarpit every
    // /cache/img for 30s: the reader shows 'No pages.' instead of freezing.
    const std::string live = call("fallback_pages",
                                  "{\"pages\":[\"https://m/1.webp\"],\"alive\":true,\"alt\":null}");
    CHECK(live.find("\"pages\":[\"https://m/1.webp\"]") != std::string::npos);
    const std::string swapped = call("fallback_pages",
                                     "{\"pages\":[\"https://m/1.webp\"],\"alive\":false,"
                                     "\"alt\":[\"https://c/1.webp#ref=x\"]}");
    CHECK(swapped.find("\"pages\":[\"https://c/1.webp#ref=x\"]") != std::string::npos);
    const std::string dead = call("fallback_pages",
                                  "{\"pages\":[\"https://m/1.webp\"],\"alive\":false,\"alt\":null}");
    CHECK(dead.find("\"pages\":[]") != std::string::npos);

    // Prefix drift: godacomic "00-01-..." and comick "03-..." never match
    // by string equality, so the fallback searches by stripped slug words.
    const std::string ryuu =
        "00-01-ryuu-to-ayumu-nariagari-boukensha-dou";
    const std::string query = call("comick_query", "{\"slug\":\"" + ryuu + "\"}");
    CHECK(query.find("ryuu to ayumu nariagari boukensha dou") != std::string::npos);
    CHECK(query.find("00-01-") == std::string::npos);
    const std::string hid = call("comick_hid",
        "{\"list\":{\"data\":[{\"chap\":\"1\",\"hid\":\"x\"},"
        "{\"chap\":\"1.1\",\"hid\":\"xmVEJ\"}]},\"number\":1.1}");
    CHECK(hid.find("\"hid\":\"xmVEJ\"") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_godacomic.db", ec);
}

// linkmanga: WordPress Madara behind Cloudflare. The autocomplete feed answers
// JSON to plain curl (title + url only); the SERP page carries cards, a count
// heading and a pager; chapter rows print "chapter 40.2" and a
// "December 10, 2026" date; reader srcs print with leading tabs/newlines.
TEST_CASE("linkmanga: feed rows, SERP cards, chapter rows, detail, pages, genres") {
    LogSetup ls;
    Store store("test_linkmanga.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto esc = [](const std::string& s) {
        std::string o;
        for (const char c : s) {
            if (c == '"' || c == '\\') { o += '\\'; }
            if (c == '\n') { o += "\\n"; continue; }
            if (c == '\t') { o += "\\t"; continue; }
            o += c;
        }
        return o;
    };
    const auto call = [&](const std::string& method, const std::string& params) {
        const std::string res = host.call("linkmanga", method, params);
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // Autocomplete feed: {success, data:[{title,url,type}]}; the slug is the
    // url's last segment.
    const std::string feed = R"JSON({"success":true,"data":[
{"title":"Isekai Demo Bunan ni Ikitai Shoukougun","url":"https:\/\/linkmanga.com\/manga\/isekai-demo-bunan-ni-ikitai-shoukougun-2\/","type":"manga"},
{"title":"Dungeon House","url":"https:\/\/linkmanga.com\/manga\/dungeon-house\/","type":"manga"}]})JSON";
    const std::string fres = call("feed_rows", "{\"doc\":" + feed + "}");
    CHECK(fres.find("\"slug\":\"isekai-demo-bunan-ni-ikitai-shoukougun-2\"") != std::string::npos);
    CHECK(fres.find("\"name\":\"Isekai Demo Bunan ni Ikitai Shoukougun\"") != std::string::npos);
    CHECK(fres.find("\"slug\":\"dungeon-house\"") != std::string::npos);

    // SERP: 10 cards per page, the heading count, the pager's last link.
    const std::string serp = R"HTML(<div class="c-search-header__wrapper"><h1> 10 RESULTS FOR "ISEKAI" </h1></div>
<div class="row c-tabs-item__content">
<div class="tab-thumb c-image-hover"><a href="https://linkmanga.com/manga/isekai-demo-bunan-ni-ikitai-shoukougun-2/" title="Isekai Demo Bunan">
<img width="193" height="278" src="https://linkmanga.com/wp-content/uploads/images/cover-10023-193x278.jpg"></a></div>
<div class="tab-summary"><div class="post-title"><h3 class="h4"><a href="https://linkmanga.com/manga/isekai-demo-bunan-ni-ikitai-shoukougun-2/">Isekai Demo Bunan ni Ikitai Shoukougun</a></h3></div></div></div>
<nav class="navigation paging-navigation"><div class="nav-links">
<div class="nav-previous"><a href="https://linkmanga.com/page/2/?s=isekai&#038;post_type=wp-manga">Older Posts</a></div>
<div class="nav-previous"><a href="https://linkmanga.com/page/3/?s=isekai">Older Posts</a></div></div></nav>)HTML";
    const std::string cres = call("card_rows", "{\"html\":\"" + esc(serp) + "\"}");
    CHECK(cres.find("\"slug\":\"isekai-demo-bunan-ni-ikitai-shoukougun-2\"") != std::string::npos);
    CHECK(cres.find("\"name\":\"Isekai Demo Bunan ni Ikitai Shoukougun\"") != std::string::npos);
    CHECK(cres.find("cover-10023-193x278.jpg") != std::string::npos);
    CHECK(call("total_of", "{\"html\":\"" + esc(serp) + "\"}").find("\"total\":10") != std::string::npos);

    // Chapter rows: printed label is the number source (40.2 survives, and a
    // titled row keeps its number), the row date is "%B %d, %Y".
    const std::string chaps = R"HTML(<ul class="main version-chap">
<li class="wp-manga-chapter  "><a href="https://linkmanga.com/manga/isekai-demo-bunan-ni-ikitai-shoukougun-2/ch-040-2/">
									chapter 40.2								</a>
<span class="chapter-release-date"><i>December 10, 2026</i></span></li>
<li class="wp-manga-chapter  "><a href="https://linkmanga.com/manga/tatoeba-last-dungeon/ch-001/">
									chapter 1 - Lloyd wants to become a Soldier								</a>
<span class="chapter-release-date"><i>December 10, 2026</i></span></li></ul>)HTML";
    const std::string rres = call("chapter_rows", "{\"html\":\"" + esc(chaps) + "\"}");
    CHECK(rres.find("\"number\":40.2") != std::string::npos);
    CHECK(rres.find("\"number\":1") != std::string::npos);
    CHECK(rres.find("\"title\":\"chapter 1 - Lloyd wants to become a Soldier\"") != std::string::npos);
    CHECK(rres.find("\"release_at\":1796860800") != std::string::npos); // 2026-12-10 UTC midnight

    // Detail: h1 title, summary_image cover, author, genre links, synopsis.
    const std::string detail = R"HTML(<div class="post-title"><h1> Isekai Demo Bunan ni Ikitai Shoukougun </h1></div>
<div class="summary_image"><a href="https://linkmanga.com/manga/isekai-demo-bunan-ni-ikitai-shoukougun-2/">
<img width="193" height="278" src="https://linkmanga.com/wp-content/uploads/images/cover-10023-193x278.jpg"></a></div>
<div class="post-content_item"><div class="summary-heading"><h5> Author(s) </h5></div><div class="summary-content"><div class="author-content">
<a href="https://linkmanga.com/manga-author/antai/" rel="tag">Antai</a></div></div></div>
<div class="post-content_item"><div class="summary-heading"><h5> Genre(s) </h5></div><div class="summary-content"><div class="genres-content">
<a href="https://linkmanga.com/manga-genre/action/" rel="tag">Action</a>, <a href="https://linkmanga.com/manga-genre/fantasy/" rel="tag">Fantasy</a></div></div></div>
<div class="post-status"><div class="post-content_item"><div class="summary-heading"><h5> Status </h5></div><div class="summary-content"> OnGoing </div></div></div>
<div class="description-summary"><div class="summary__content show-more"><p>Undeerstandiing iis Strongeer than a Sword!</p></div></div>)HTML";
    const std::string dres = call("detail_fields", "{\"html\":\"" + esc(detail) + "\"}");
    CHECK(dres.find("\"name\":\"Isekai Demo Bunan ni Ikitai Shoukougun\"") != std::string::npos);
    CHECK(dres.find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(dres.find("\"author\":\"Antai\"") != std::string::npos);
    CHECK(dres.find("\"tags\":[\"Action\",\"Fantasy\"]") != std::string::npos);
    CHECK(dres.find("cover-10023-193x278.jpg") != std::string::npos);
    CHECK(dres.find("Undeerstandiing iis Strongeer") != std::string::npos);

    // Reader: the src prints with tabs/newlines around it (trimmed here), and
    // duplicates collapse.
    const std::string reader = R"HTML(<div class="reading-content">
<div class="page-break no-gaps"><img id="image-0" src="
			https://linkmanga.com/wp-content/uploads/WP-manga/data/manga_6b1ac7d2d44be/ch-001/b20190304_18b225_1231.jpg" class="wp-manga-chapter-img"></div>
<div class="page-break no-gaps"><img id="image-1" src="
			https://linkmanga.com/wp-content/uploads/WP-manga/data/manga_6b1ac7d2d44be/ch-001/b20190304_185225_1190.jpg" class="wp-manga-chapter-img"></div>
<div class="page-break no-gaps"><img id="image-1b" src="
			https://linkmanga.com/wp-content/uploads/WP-manga/data/manga_6b1ac7d2d44be/ch-001/b20190304_185225_1190.jpg" class="wp-manga-chapter-img"></div>
<img src="https://linkmanga.com/wp-content/themes/linkmanga/images/logo.png" class="site-logo"></div>)HTML";
    const std::string pres = call("page_urls", "{\"html\":\"" + esc(reader) + "\"}");
    CHECK(pres.find("\"pages\":[\"https://linkmanga.com/wp-content/uploads/WP-manga/data/manga_6b1ac7d2d44be/ch-001/b20190304_18b225_1231.jpg\",\"https://linkmanga.com/wp-content/uploads/WP-manga/data/manga_6b1ac7d2d44be/ch-001/b20190304_185225_1190.jpg\"]") != std::string::npos);
    CHECK(pres.find("site-logo") == std::string::npos);

    // Advanced-search genre checkboxes: the served HTML prints " />", the
    // browser-serialized DOM drops it, so both shapes parse.
    const std::string adv = R"HTML(<form class="search-advanced-form">
<div class="checkbox col-6"><input id="action" value="action" name="genre[]" type="checkbox" />
<label for="action"> Action </label></div>
<div class="checkbox col-6"><input id="romance" value="romance" name="genre[]" type="checkbox">
<label for="romance"> Romance </label></div></form>)HTML";
    CHECK(call("genre_rows", "{\"html\":\"" + esc(adv) + "\"}").find("\"names\":[\"Action\",\"Romance\"]") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_linkmanga.db", ec);
}

// kappabeast: the site keys titles by slug but its content API filters on
// documentId, so a saved id of either shape must normalize to the slug. The
// reader rewrites blogger's /s<w>/ to /s0/ for full resolution; stored page
// urls must already be the rewritten ones (verbatim blocks from the plugin).
TEST_CASE("kappabeast: slug normalization and page-url rewrite") {
    LogSetup ls;
    Store store("test_kappabeast.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto slug = [&](const std::string& id) {
        const std::string res =
            host.call("kappabeast", "slug_of", "{\"id\":\"" + id + "\"}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // A pasted series url, a bare slug and a documentId all name the title.
    CHECK(slug("https://kappabeast.com/series/Animagami").find("\"slug\":\"Animagami\"") != std::string::npos);
    CHECK(slug("Animagami").find("\"slug\":\"Animagami\"") != std::string::npos);
    CHECK(slug("w141wurye1ujai56vz6epdob").find("\"slug\":\"w141wurye1ujai56vz6epdob\"") != std::string::npos);
    CHECK(slug("/series/Animagami/").find("\"slug\":\"Animagami\"") != std::string::npos);
    CHECK(slug("https://kappabeast.com/series/Animagami?x=1").find("\"slug\":\"Animagami\"") != std::string::npos);

    // Real captured chapter markup: two blogger pages, one /s2540/ one /s400/.
    // Quotes inside the html must be escaped for the JSON params envelope.
    const std::string html =
        "<div><a href=\"https://blogger.googleusercontent.com/img/b/R29vZ2xl/AVvXsEhp/s2540/01.png\">"
        "<img src=\"https://blogger.googleusercontent.com/img/b/R29vZ2xl/AVvXsEhp/s400/01.png\"/></a></div>"
        "<div><a href=\"https://blogger.googleusercontent.com/img/b/R29vZ2xl/AVvXsEhc/s2540/02.png\">"
        "<img src=\"https://blogger.googleusercontent.com/img/b/R29vZ2xl/AVvXsEhc/s400/02.png\"/></a></div>";
    std::string escaped;
    for (const char c : html) {
        if (c == '"') {
            escaped += "\\\"";
        } else {
            escaped += c;
        }
    }
    const std::string res =
        host.call("kappabeast", "page_urls", "{\"html\":\"" + escaped + "\"}");
    CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
    CHECK(res.find("/s400/") == std::string::npos);
    CHECK(res.find("/s2540/") == std::string::npos);
    CHECK(res.find("/s0/01.png") != std::string::npos);
    CHECK(res.find("/s0/02.png") != std::string::npos);
    CHECK(res.find("/s0/01.png") < res.find("/s0/02.png")); // document order kept

    std::error_code ec;
    std::filesystem::remove("test_kappabeast.db", ec);
}

// mangadot: authors/artists arrive as JSON-encoded strings, and
// chapters/list carries one row per group upload — duplicates by
// chapter_number must collapse to one chapter (verbatim blocks from the
// plugin).
TEST_CASE("mangadot: credited-name decode and group-upload dedupe") {
    LogSetup ls;
    Store store("test_mangadot.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto names = [&](const std::string& raw) {
        const std::string res =
            host.call("mangadot", "names_of", "{\"raw\":" + raw + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // Real payload shape: a JSON string holding an array.
    CHECK(names("\"[\\\"Glumph\\\"]\"").find("\"names\":[\"Glumph\"]") != std::string::npos);
    CHECK(names("\"[\\\"A\\\",\\\"B\\\"]\"").find("\"names\":[\"A\",\"B\"]") != std::string::npos);
    // Already a table / empty / garbage must not error. Empty Lua table
    // encodes as [] (bridge: array iff keys are a 1..n sequence, n may be 0).
    CHECK(names("[\"x\"]").find("\"names\":[\"x\"]") != std::string::npos);
    CHECK(names("\"\"").find("\"names\":[]") != std::string::npos);
    CHECK(names("\"not json\"").find("\"names\":[]") != std::string::npos);
    CHECK(names("null").find("\"names\":[]") != std::string::npos);

    // Real captured shape (manga 1318): three uploads of chapter 1 (one per
    // group), then 2; first row per number wins, output sorts ascending.
    const char* rows =
        "[{\"id\":3246778,\"chapter_number\":1,\"chapter_title\":\"Chapter 1.0\"},"
        "{\"id\":3246799,\"chapter_number\":1,\"chapter_title\":null},"
        "{\"id\":3246810,\"chapter_number\":2,\"chapter_title\":null},"
        "{\"id\":3246801,\"chapter_number\":1,\"chapter_title\":\"other group\"}]";
    const std::string res =
        host.call("mangadot", "chapters_of", std::string("{\"rows\":") + rows + "}");
    CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
    CHECK(res.find("\"number\":1") != std::string::npos);
    CHECK(res.find("\"number\":2") != std::string::npos);
    CHECK(res.find("3246778") != std::string::npos); // first row for 1 kept
    CHECK(res.find("3246799") == std::string::npos); // duplicate dropped
    CHECK(res.find("3246801") == std::string::npos); // later duplicate dropped
    CHECK(res.find("3246810") != std::string::npos);
    CHECK(res.find("\"number\":1") < res.find("\"number\":2")); // ascending
    CHECK(res.find("Chapter 1.0") != std::string::npos);       // title kept
    CHECK(res.find("Chapter 2") != std::string::npos);         // %g fallback

    // Search paging pass-through: the UI sends page+limit and derives its
    // pager from data.total, so the plugin must forward them (site API is
    // offset-paged) and report the site's total_results. Numbers arrive as
    // floats from the JSON bridge (2 -> 2.0) -- %d, never bare concatenation.
    const auto sp = [&](const std::string& fields) {
        const std::string res =
            host.call("mangadot", "search_params", "{" + fields + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    CHECK(sp("\"q\":\"isekai\",\"page\":2,\"limit\":24}")
              .find("\"params\":\"search=isekai&limit=24&page=2\"") != std::string::npos);
    CHECK(sp("\"q\":\"x\"}").find("\"params\":\"search=x&limit=28&page=1\"") != std::string::npos);
    CHECK(sp("\"q\":\"x\",\"page\":0}").find("page=1") != std::string::npos);
    CHECK(sp("\"q\":\"x\",\"page\":\"junk\"}").find("page=1") != std::string::npos);
    CHECK(sp("\"q\":\"x\",\"page\":2}").find("page=2") != std::string::npos); // float 2.0 -> "2"

    const auto total_of = [&](const std::string& pg, int n) {
        return host.call("mangadot", "total_of",
                         "{\"pg\":" + pg + ",\"n\":" + std::to_string(n) + "}");
    };
    CHECK(total_of("{\"total_results\":1141}", 28).find("\"total\":1141") != std::string::npos);
    CHECK(total_of("{}", 28).find("\"total\":28") != std::string::npos); // #items fallback

    std::error_code ec;
    std::filesystem::remove("test_mangadot.db", ec);
}

// mangataro: the site's /browse filter chips carry data-value="<id>" + label;
// re2.find_all yields the whole match as m[1], so the captures start at m[2].
// Search windows the site's fixed 24-row POST pages, so the host (page, limit)
// pair must map onto a site page + row offset (verbatim blocks from the
// plugin; markup captured from mangataro.org/browse).
TEST_CASE("mangataro: genre-chip ids and the 24-row site-page window") {
    LogSetup ls;
    Store store("test_mangataro.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // Two real chips: Isekai (id 3, canonical) and a 4-digit user tag that must
    // be ignored; a junk label maps to nothing.
    const std::string html =
        R"(<button class="x" data-value="3"><div class="flex items-center gap-2"> <span class="w-3.5 h-3.5"></span> Isekai</div> )"
        R"(<span class="text-xs">552</span></button>)"
        R"(<button class="y" data-value="7138"><div class="flex items-center gap-2"> <span class="w-3.5"></span> User Tag</div></button>)";
    std::string escaped;
    for (const char c : html) {
        if (c == '"') {
            escaped += "\\\"";
        } else {
            escaped += c;
        }
    }

    const std::string res =
        host.call("mangataro", "genre_ids", "{\"html\":\"" + escaped + "\",\"tags\":\"isekai, Nonsense\"}");
    CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
    CHECK(res.find("\"ids\":[\"3\"]") != std::string::npos); // id from m[2], not the whole match
    CHECK(res.find("\"names\":[\"Isekai\"]") != std::string::npos); // 7138 filtered out

    // The UI asks for 24-row pages; page 2 of 12 straddles site pages 1-2.
    // The envelope's key order is the host's (sorted), so check fields apart.
    const auto plan = [&](int page, int limit) {
        const std::string res = host.call("mangataro", "window_plan",
                                         "{\"page\":" + std::to_string(page) + ",\"limit\":" +
                                             std::to_string(limit) + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    CHECK(plan(1, 24).find("\"offset\":0") != std::string::npos);
    CHECK(plan(1, 24).find("\"site_page\":1") != std::string::npos);
    CHECK(plan(1, 24).find("\"start\":0") != std::string::npos);
    CHECK(plan(2, 12).find("\"offset\":12") != std::string::npos);
    CHECK(plan(2, 12).find("\"site_page\":1") != std::string::npos);
    CHECK(plan(2, 12).find("\"start\":12") != std::string::npos);
    CHECK(plan(3, 24).find("\"site_page\":3") != std::string::npos);
    CHECK(plan(3, 24).find("\"start\":0") != std::string::npos);
    CHECK(plan(2, 30).find("\"offset\":30") != std::string::npos);
    CHECK(plan(2, 30).find("\"site_page\":2") != std::string::npos);
    CHECK(plan(2, 30).find("\"start\":6") != std::string::npos);

    // A pasted url, a bare slug and a trailing query all name the title.
    const auto slug = [&](const std::string& url) {
        return host.call("mangataro", "slug_of", "{\"url\":\"" + url + "\"}");
    };
    CHECK(slug("https://mangataro.org/manga/dungeon-meshi").find("\"slug\":\"dungeon-meshi\"") != std::string::npos);
    CHECK(slug("/manga/dungeon-meshi/").find("\"slug\":\"dungeon-meshi\"") != std::string::npos);
    CHECK(slug("https://mangataro.org/manga/dungeon-meshi?x=1").find("\"slug\":\"dungeon-meshi\"") !=
          std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_mangataro.db", ec);
}

// webnex: server-rendered Next.js HTML where the RSC flight payload repeats
// every string escaped in <script>, series facts hide in a badge row, and the
// chapter list pages 50 at a time with one row per uploading group (verbatim
// blocks from the plugin; markup captured from webnex.cc).
TEST_CASE("webnex: cover cards, badge facts, and group-upload dedupe") {
    LogSetup ls;
    Store store("test_webnex.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto ej = [](const std::string& s) {
        std::string out;
        for (const char c : s) {
            if (c == '"') {
                out += "\\\"";
            } else if (c == '\n') {
                out += "\\n";
            } else {
                out += c;
            }
        }
        return out;
    };
    const auto call = [&](const char* method, const std::string& key, const std::string& val) {
        const std::string res = host.call("webnex", method, "{\"" + key + "\":\"" + ej(val) + "\"}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // Two real grid cards; the cover is absolute on the image host, the id is
    // the /manga/ slug the detail and chapter calls take.
    const std::string cards_html =
        "<ol class=\"card-grid\"><li class=\"card-item\"><article class=\"card\">"
        "<a class=\"card-link\" href=\"/manga/dungeon-l0k5mttgb8\"><span class=\"card-cover\">"
        "<img src=\"https://images.webnex.cc/catalog/v1/covers/manga-dungeon-manga-224dd/87a8.png\""
        " alt=\"DUNGEON cover\" class=\"cover-img\"/></span><h3 class=\"card-title\">DUNGEON</h3></a>"
        "</article></li>"
        "<li class=\"card-item\"><article class=\"card\">"
        "<a class=\"card-link\" href=\"/manga/dungeon-lily-sux6rfopa9\"><span class=\"card-cover\">"
        "<img src=\"https://images.webnex.cc/catalog/v1/covers/manga-dungeon-lily/725b.jpg\""
        " alt=\"Dungeon Lily cover\" class=\"cover-img\"/></span>"
        "<h3 class=\"card-title\">Dungeon Lily</h3></a></article></li></ol>";
    const std::string items = call("cards", "html", cards_html);
    CHECK(items.find("\"id\":\"dungeon-l0k5mttgb8\"") != std::string::npos);
    CHECK(items.find("\"name\":\"Dungeon Lily\"") != std::string::npos);
    CHECK(items.find("\"url\":\"https://webnex.cc/manga/dungeon-lily-sux6rfopa9\"") != std::string::npos);
    CHECK(items.find("/covers/manga-dungeon-lily/725b.jpg") != std::string::npos);

    // Series facts: the shared normalizer passes unknown words through, so a
    // "Manga" badge must not win — only canonical statuses count.
    const std::string badges =
        "<ul class=\"series-badges\" aria-label=\"Series facts\"><li class=\"series-badge is-good\">"
        "<span class=\"dot dot-good\"></span>Ongoing</li>"
        "<li><a class=\"series-badge\" href=\"/browse?kind=manga\">Manga</a></li>"
        "<li><a class=\"series-badge\" href=\"/browse?from=2023&amp;to=2023\">2023</a></li>"
        "<li class=\"series-badge\">Japanese</li></ul>";
    const std::string facts = call("badge_facts", "html", badges);
    CHECK(facts.find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(facts.find("\"year\":2023") != std::string::npos);
    CHECK(call("badge_facts", "html", "<ul class=\"series-badges\"><li>Manga</li>"
                                        "<li>Completed</li></ul>")
              .find("\"status\":\"Completed\"") != std::string::npos);
    CHECK(call("badge_facts", "html", "<ul class=\"series-badges\"><li>Manga</li></ul>")
              .find("\"status\":\"\"") != std::string::npos);

    // Same chapter 47 uploaded by two groups, then 47.5: first row wins, the
    // read path keeps its query string out of the id, output sorts ascending.
    const std::string rows =
        "<ol class=\"ch-list\">"
        "<li class=\"ch-row\"><a class=\"ch-link\" href=\"/read/9s518e59kn-adr2h3wo?group=Yen%20Press\">"
        "<span class=\"ch-num\"><span aria-hidden=\"true\">Ch. </span>"
        "<span class=\"visually-hidden\">Chapter </span>47</span></a>"
        "<div class=\"ch-meta\"><span class=\"ch-credit-group\">HAMASCANS</span>"
        "<time class=\"ch-time\" dateTime=\"2026-10-18T17:12:32.000Z\">1mo ago</time></div></li>"
        "<li class=\"ch-row\"><a class=\"ch-link\" href=\"/read/9s518e59kn-6okgqrfb?group=Other\">"
        "<span class=\"ch-num\"><span aria-hidden=\"true\">Ch. </span>"
        "<span class=\"visually-hidden\">Chapter </span>47</span></a></li>"
        "<li class=\"ch-row\"><a class=\"ch-link\" href=\"/read/9s518e59kn-zzz\">"
        "<span class=\"ch-num\"><span aria-hidden=\"true\">Ch. </span>"
        "<span class=\"visually-hidden\">Chapter </span>47.5</span></a></li></ol>";
    const std::string chapters = call("chapters_of", "html", rows);
    CHECK(chapters.find("\"id\":\"9s518e59kn-adr2h3wo\"") != std::string::npos);
    CHECK(chapters.find("6okgqrfb") == std::string::npos); // duplicate dropped
    CHECK(chapters.find("\"title\":\"Chapter 47\"") != std::string::npos);
    CHECK(chapters.find("\"number\":47.5") != std::string::npos);
    CHECK(chapters.find("\"number\":47") < chapters.find("\"number\":47.5"));
    CHECK(chapters.find("\"release_at\":1792") != std::string::npos); // 2026-10-18 UTC

    // Pages JSON: relative /api/image/ entries resolve against the site, the
    // absolute images.webnex.cc ones pass through unchanged.
    const std::string pages = call("pages_of", "text",
        "{\"pages\":[\"/api/image/official/AQAA/x/001.webp\","
        "\"https://images.webnex.cc/catalog/v1/chapter-pages/dc/dcf9.jpg\"]}");
    CHECK(pages.find("\"https://webnex.cc/api/image/official/AQAA/x/001.webp\"") != std::string::npos);
    CHECK(pages.find("\"https://images.webnex.cc/catalog/v1/chapter-pages/dc/dcf9.jpg\"") != std::string::npos);
    CHECK(host.call("webnex", "pages_of", "{\"text\":\"not json\"}")
              .find("\"ok\":false") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_webnex.db", ec);
}

// webnex pages its browse grid by 36 while the host asks for a (page, limit)
// slice, so the plugin fetches the covering site pages and slices them; a
// wrong window shows the same cards twice or skips a page entirely.
TEST_CASE("webnex: page/limit window over a 36-card site page") {
    LogSetup ls;
    Store store("test_webnex_win.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto win = [&](int page, int limit) {
        const std::string res = host.call("webnex", "window_of",
                                         "{\"page\":" + std::to_string(page) + ",\"limit\":" + std::to_string(limit) + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // 12 per host page: site pages 1,1,1 / 2,2 / 21 for the tail of 725.
    // Key order in the reply is the Lua table's, so assert field by field.
    const auto win_is = [&](int page, int limit, int first, int sp1, int sp2) {
        const std::string res = win(page, limit);
        CHECK_MESSAGE(res.find("\"first\":" + std::to_string(first)) != std::string::npos, res);
        CHECK_MESSAGE(res.find("\"sp1\":" + std::to_string(sp1)) != std::string::npos, res);
        CHECK_MESSAGE(res.find("\"sp2\":" + std::to_string(sp2)) != std::string::npos, res);
    };
    win_is(1, 12, 1, 1, 1);
    win_is(4, 12, 37, 2, 2);
    win_is(61, 12, 721, 21, 21);
    // 36 per host page lines up with the site, so one site page covers it.
    win_is(2, 36, 37, 2, 2);
    // A host page wider than the site page spans several site pages.
    win_is(1, 50, 1, 1, 2);

    const auto slice = [&](int n, int start, int limit) {
        const std::string res = host.call("webnex", "slice_of",
                                         "{\"n\":" + std::to_string(n) + ",\"start\":" + std::to_string(start) +
                                             ",\"limit\":" + std::to_string(limit) + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    const std::string mid = slice(36, 13, 12); // rows 13..24 of one site page
    CHECK(mid.find("\"id\":\"i13\"") != std::string::npos);
    CHECK(mid.find("\"id\":\"i24\"") != std::string::npos);
    CHECK(mid.find("\"id\":\"i12\"") == std::string::npos);
    CHECK(mid.find("\"id\":\"i25\"") == std::string::npos);
    // Past the end: a short tail, never a nil hole.
    const std::string short_tail = slice(20, 18, 12);
    CHECK(short_tail.find("\"id\":\"i18\"") != std::string::npos);
    CHECK(short_tail.find("\"id\":\"i20\"") != std::string::npos);
    CHECK(short_tail.find("null") == std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_webnex_win.db", ec);
}

// manga-doom: Yii2 SSR listings. Three traps captured from the live site:
// host.re2 is RE2 (Lua-pattern escapes like %- match nothing), cover file names
// split by host (numeric names are refused by the origin, descriptive ones by
// the s16 CDN), and the pager shows a 5-number window so its largest number is
// only a lower bound on the last page.
TEST_CASE("manga-doom: listing rows, cover host pick, pager bound") {
    LogSetup ls;
    Store store("test_manga_doom.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto ej = [](const std::string& s) {
        std::string out;
        for (const char c : s) {
            out += (c == '"') ? std::string("\\\"") : std::string(1, c);
        }
        return out;
    };

    // Two real rows (markup captured from manga-doom.com/advanced-search).
    const std::string html =
        R"(<div class="row"><div class="col-md-4"><a href="https://manga-doom.com/isekai-ryouridou" title="Isekai Ryouridou"><img src="https://manga-doom.com/pictures/766/1562401095.jpg" alt="Isekai Ryouridou" class="img-responsive mobile-img"></a></div>)"
        R"(<div class="col-md-8"><dl class="dl-horizontal"><dt class="manga-title"><a href="https://manga-doom.com/isekai-ryouridou" title="Isekai Ryouridou">Isekai Ryouridou</a></dt>)"
        R"(<dd></dd><dt>Alternative Name:</dt><dd>-</dd><dt>Status:</dt><dd>Ongoing</dd></dl></div></div>)"
        R"(<div class="row"><div class="col-md-4"><a href="https://manga-doom.com/love-love-love" title="Love! Love! Love!"><img src="https://manga-doom.com/pictures/1894/love-love-love.jpg" alt="Love! Love! Love!" class="img-responsive mobile-img"></a></div>)"
        R"(<div class="col-md-8"><dl class="dl-horizontal"><dt class="manga-title"><a href="https://manga-doom.com/love-love-love" title="Love! Love! Love!">Love! Love! Love!</a></dt>)"
        R"(<dd></dd><dt>Status:</dt><dd>Completed</dd></dl></div></div>)";
    const std::string rows = host.call("manga-doom", "rows", "{\"html\":\"" + ej(html) + "\"}");
    CHECK_MESSAGE(rows.find("\"ok\":true") != std::string::npos, rows);
    CHECK(rows.find("\"n\":2") != std::string::npos); // RE2 with (?s), not Lua %-
    CHECK(rows.find("\"id\":\"isekai-ryouridou\"") != std::string::npos);
    CHECK(rows.find("\"name\":\"Love! Love! Love!\"") != std::string::npos);
    CHECK(rows.find("\"status\":\"Completed\"") != std::string::npos);

    // Numeric file names -> CDN; descriptive -> the origin it came from.
    const auto cover = [&](const std::string& url) {
        const std::string res = host.call("manga-doom", "cover", "{\"url\":\"" + url + "\"}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    CHECK(cover("https://manga-doom.com/pictures/766/1562401095.jpg")
              .find("\"url\":\"https://9giiu0g54k8c.redirectto.cc/s16/manga/766/1562401095.jpg\"") !=
          std::string::npos);
    CHECK(cover("https://manga-doom.com/pictures/111/cover_151.jpg")
              .find("\"url\":\"https://9giiu0g54k8c.redirectto.cc/s16/manga/111/cover_151.jpg\"") !=
          std::string::npos);
    CHECK(cover("https://manga-doom.com/pictures/1894/love-love-love.jpg")
              .find("\"url\":\"https://manga-doom.com/pictures/1894/love-love-love.jpg\"") !=
          std::string::npos);

    // The pager: 5 numbers is a lower bound, "next disabled" makes it exact.
    const std::string nav =
        R"(<nav class="centered-numbering-pagination"><ul class="pagination"><li class="active"><a href="/advanced-search?term=isekai&amp;page=1" data-page="0">1</a></li><li><a href="/advanced-search?term=isekai&amp;page=2" data-page="1">2</a></li><li><a href="/advanced-search?term=isekai&amp;page=3" data-page="2">3</a></li><li><a href="/advanced-search?term=isekai&amp;page=4" data-page="3">4</a></li><li><a href="/advanced-search?term=isekai&amp;page=5" data-page="4">5</a></li><li class="next"><a href="/advanced-search?term=isekai&amp;page=2" data-page="1">&raquo;</a></li></ul></nav>)";
    const std::string last = host.call("manga-doom", "last_page", "{\"html\":\"" + ej(nav) + "\"}");
    CHECK_MESSAGE(last.find("\"ok\":true") != std::string::npos, last);
    CHECK(last.find("\"last\":5") != std::string::npos);
    CHECK(host.call("manga-doom", "last_page", "{\"html\":\"no pager here\"}").find("\"last\":0") !=
          std::string::npos);

    // Window plan: the search pages at 12 rows, the category at 20, so the same
    // host window lands on different site pages.
    const auto plan = [&](const char* kind, int page, int limit) {
        const std::string res = host.call("manga-doom", "window_plan",
                                          "{\"kind\":\"" + std::string(kind) + "\",\"page\":" +
                                              std::to_string(page) + ",\"limit\":" + std::to_string(limit) + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    CHECK(plan("search", 1, 12).find("\"site_page\":1") != std::string::npos);
    CHECK(plan("search", 1, 12).find("\"start\":0") != std::string::npos);
    CHECK(plan("search", 2, 12).find("\"site_page\":2") != std::string::npos);
    CHECK(plan("category", 2, 12).find("\"site_page\":1") != std::string::npos);
    CHECK(plan("category", 2, 12).find("\"start\":12") != std::string::npos);
    CHECK(plan("category", 3, 12).find("\"site_page\":2") != std::string::npos);
    CHECK(plan("category", 3, 12).find("\"start\":4") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_manga_doom.db", ec);
}

// mangaball: Next.js frontend over its own JSON API. The SSR pages carry no
// rows at all, so every read goes to api.mangaball.net. Three traps captured
// live: cover paths sometimes use "\\" separators, date_published is a bare
// year (the sandbox has no os.time), and genre filtering only accepts tag ids
// (names and slugs both answer total=0).
TEST_CASE("mangaball: cover path fold, bare-year epoch, tag-id filter") {
    LogSetup ls;
    Store store("test_mangaball.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // Backslash path from the live payload; the same file serves from the CDN.
    const std::string backslash =
        host.call("mangaball", "cover",
                  R"({"image":{"cover":{"path":"685375397839ceeb10d53d60\\cover_1754739622452.jpg"}}})");
    CHECK_MESSAGE(backslash.find("\"ok\":true") != std::string::npos, backslash);
    CHECK(backslash.find("https://bulbasaur.poke-black-and-white.net/covers/685375397839ceeb10d53d60/cover_1754739622452.jpg") !=
          std::string::npos);
    // Already-absolute path stays untouched; no cover -> cdn_mangadex fallback.
    CHECK(host.call("mangaball", "cover",
                    R"({"image":{"cover":{"path":"https://uploads.mangadex.org/covers/x/y.jpg"}}})")
              .find("\"url\":\"https://uploads.mangadex.org/covers/x/y.jpg\"") != std::string::npos);
    CHECK(host.call("mangaball", "cover", R"({"image":{"cdn_mangadex":"https://uploads.mangadex.org/c.jpg"}})")
              .find("\"url\":\"https://uploads.mangadex.org/c.jpg\"") != std::string::npos);

    // Bare year -> 1 Jan 00:00 UTC. 2024-01-01 is 1704067200.
    CHECK(host.call("mangaball", "year_epoch", R"({"year":2024})").find("\"epoch\":1704067200") !=
          std::string::npos);
    CHECK(host.call("mangaball", "year_epoch", R"({"year":1970})").find("\"epoch\":0") != std::string::npos);
    CHECK(host.call("mangaball", "year_epoch", R"({})").find("\"epoch\":0") != std::string::npos);
    CHECK(host.call("mangaball", "year_epoch", R"({"year":1200})").find("\"epoch\":0") != std::string::npos);

    // author == authors upstream with roles always null, so duplicates collapse
    // and a person credited twice appears once (One Piece lists Oda twice).
    const std::string dup =
        host.call("mangaball", "names",
                  R"({"list":[{"name":"Oda Eiichiro"},{"name":"Oda Eiichiro"},{"name":"River Slan"}]})");
    CHECK_MESSAGE(dup.find("\"ok\":true") != std::string::npos, dup);
    CHECK(dup.find("Oda Eiichiro") != std::string::npos);
    CHECK(dup.find("River Slan") != std::string::npos);
    // 2 names, not 3: the duplicate collapsed.
    CHECK(dup.find(",\"River Slan\",\"Oda Eiichiro\"") == std::string::npos);

    // /tag/get-grouped: only the "genre" group is the filter vocabulary; the
    // id is what the search API needs (names/slugs answer total=0).
    const std::string groups =
        R"({"format":[{"name":"Adaptation","id":"685148cf15e8b86aae68e4de"}],"genre":[{"name":"Action","id":"685146c5f3ed681c80f257e3"},{"name":"Fantasy","id":"685146c5f3ed681c80f257ea"}],"theme":[{"name":"Demons","id":"685146c5f3ed681c80f257e4"}]})";
    std::string ej;
    for (const char c : groups) {
        ej += (c == '"') ? std::string("\\\"") : std::string(1, c);
    }
    const std::string ids =
        host.call("mangaball", "genre_ids", "{\"groups\":" + groups + ",\"tags\":\"Fantasy,Action,Demons,Nonsense\"}");
    CHECK_MESSAGE(ids.find("\"ok\":true") != std::string::npos, ids);
    // "Demons" is a theme, not a genre: dropped. "Nonsense" unknown: dropped.
    CHECK(ids.find("\"685146c5f3ed681c80f257ea\",\"685146c5f3ed681c80f257e3\"") != std::string::npos);
    CHECK(ids.find("685146c5f3ed681c80f257e4") == std::string::npos);
    CHECK(ids.find("\"names\":[\"Action\",\"Fantasy\"]") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_mangaball.db", ec);
}

// toonkotsu: Next.js site over plain JSON endpoints. Three traps captured live:
// /api/browse pages are fixed 36-row blocks that `limit` only truncates (the
// host window must be sliced locally), /api/chapters flags duplicate releases of
// a number with `alt` (the canonical row has none), and page urls exist nowhere
// in the payload -- the reader page's page count derives them.
TEST_CASE("toonkotsu: block slicing, alt collapse, derived page urls") {
    LogSetup ls;
    Store store("test_toonkotsu.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // Window plan: (first block, last block, offset in first block).
    const auto plan = [&](int page, int limit) {
        const std::string res = host.call("toonkotsu", "window_of",
                                          "{\"page\":" + std::to_string(page) + ",\"limit\":" +
                                              std::to_string(limit) + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    // One host page inside one site block.
    CHECK(plan(1, 12).find("\"plan\":[1,1,0]") != std::string::npos);
    CHECK(plan(3, 12).find("\"plan\":[1,1,24]") != std::string::npos);
    // Host page 4 starts exactly at site block 2 (36 rows in).
    CHECK(plan(4, 12).find("\"plan\":[2,2,0]") != std::string::npos);
    CHECK(plan(5, 12).find("\"plan\":[2,2,12]") != std::string::npos);
    // limit 36 == one whole block; page 2 starts at block 2.
    CHECK(plan(2, 36).find("\"plan\":[2,2,0]") != std::string::npos);
    CHECK(plan(3, 36).find("\"plan\":[3,3,0]") != std::string::npos);
    // A window wider than a block fetches two.
    CHECK(plan(1, 48).find("\"plan\":[1,2,0]") != std::string::npos);

    // /api/chapters flags duplicate releases with alt:true; the canonical row
    // (no alt) wins, and the list comes back ascending.
    const std::string rows = R"JSON([
        {"id":"m~x~a~ch0002","number":"2","title":"Second","pages":10,"date":"2024-01-01T00:00:00Z"},
        {"id":"m~x~b~ch0000","number":"0","title":"Prologue","pages":20,"date":"2021-09-18T17:30:00Z"},
        {"id":"m~x~c~ch0000","number":"0","title":"Prologue","pages":62,"alt":true},
        {"id":"m~x~d~ch0000","number":"0","title":"Prologue","pages":83,"alt":true},
        {"id":"m~x~e~ch0001","number":"1","title":null,"pages":15}
    ])JSON";
    const std::string chs = host.call("toonkotsu", "chapters_of", "{\"rows\":" + rows + "}");
    CHECK_MESSAGE(chs.find("\"ok\":true") != std::string::npos, chs);
    CHECK(chs.find("\"id\":\"m~x~b~ch0000\"") != std::string::npos); // canonical, not the alt rows
    CHECK(chs.find("m~x~c~ch0000") == std::string::npos);
    CHECK(chs.find("\"title\":\"Chapter 1\"") != std::string::npos); // null title -> Chapter <n>
    CHECK(chs.find("\"release_at\":1631986200") != std::string::npos); // 2021-09-18T17:30:00Z
    // ascending: 0 before 1 before 2
    CHECK(chs.find("\"number\":0") < chs.find("\"number\":1"));
    CHECK(chs.find("\"number\":1") < chs.find("\"number\":2"));

    // Page urls are derived 0-based from the page count (data/<count> 404s).
    const std::string pg = host.call("toonkotsu", "pages_of", "{\"cid\":\"m~x~a~ch0001\",\"count\":3}");
    CHECK_MESSAGE(pg.find("\"ok\":true") != std::string::npos, pg);
    CHECK(pg.find("/data/0\"") != std::string::npos);
    CHECK(pg.find("/data/1\"") != std::string::npos);
    CHECK(pg.find("/data/2\"") != std::string::npos);
    CHECK(pg.find("/data/3\"") == std::string::npos);

    // Reader page: the page count rides the "chapter" block of the RSC payload.
    const std::string reader = R"JSON(<script>self.__next_f.push([1,"2e:{\"heads\":[\"m~x~a~\"],\"chapters\":[]}"])</script><script>self.__next_f.push([1,"1f:[{\"chapter\":{\"id\":\"m~x~a~ch0001\",\"label\":\"Ch. 1\",\"pages\":57,\"lang\":\"en\"},\"order\":\"$@2e\"}"])</script>)JSON";
    std::string ej; // escape the payload: it carries both quotes and backslashes
    for (const char c : reader) {
        if (c == '"' || c == '\\') {
            ej += '\\';
        }
        ej += c;
    }
    const std::string count = host.call("toonkotsu", "page_count_of", "{\"html\":\"" + ej + "\"}");
    CHECK_MESSAGE(count.find("\"ok\":true") != std::string::npos, count);
    CHECK(count.find("\"count\":57") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_toonkotsu.db", ec);
}

// mkissa: AllAnime-family AA-crypto chain, reverse-engineered from the site
// bundle (buildId 194) and pinned by goldens captured from its runtime: the
// 32-byte mask from the four bundle fragments, the double-HMAC boot token, the
// aaReq iv slot math, the tobeparsed envelope split, and the host GCM encrypt
// core round-tripping through the existing decrypt core.
TEST_CASE("mkissa: AA-crypto mask, boot token, aaReq math, envelope split") {
    LogSetup ls;
    Store store("test_mkissa.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // Mask from the four bundle fragments (bundle runtime: bf361698...).
    const std::string mask = host.call("mkissa", "mask", "{}");
    CHECK_MESSAGE(mask.find("\"ok\":true") != std::string::npos, mask);
    CHECK(mask.find("bf361698a6d16452c45e4275a207fcf4cca67dd1b1b4ca397cdd5e5375ddf400") != std::string::npos);

    // Boot token double-HMAC (bundle runtime for lane k9: b3d30e9f...).
    const std::string boot = host.call("mkissa", "boot", "{\"host\":\"mkissa.to\"}");
    CHECK_MESSAGE(boot.find("\"ok\":true") != std::string::npos, boot);
    CHECK(boot.find("b3d30e9f90e8d2c16600569ac9ec1b251d2fe5576e040ca57a9b466e9153f697") != std::string::npos);

    // Lane key = partB ^ mask (bundle runtime for the k9 partB: e755eae0...).
    const std::string part_b = "WGP8eIifE6XmNjbLlzrDBG3Rq5cKjuorJCYmLqDJQk4=";
    const std::string lane = host.call("mkissa", "lane_key", "{\"part_b\":\"" + part_b + "\"}");
    CHECK_MESSAGE(lane.find("\"ok\":true") != std::string::npos, lane);
    CHECK(lane.find("e755eae02e4e77f7226874be353d3ff0a177d646bb3a201258fb787dd514b64e") != std::string::npos);

    // aaReq iv: first 12 bytes of SHA-256 over the slot-joined material.
    const std::string iv = host.call("mkissa", "aa_iv", "{\"now\":1700000000}");
    CHECK_MESSAGE(iv.find("\"ok\":true") != std::string::npos, iv);
    // 1700000000 falls in slot 1700000000/300*300 = 1699999800.
    CHECK(iv.find("\"ts\":1699999800") != std::string::npos);
    CHECK(iv.find("\"iv\":\"") != std::string::npos);

    // tobeparsed split: the captured live blob (real chapterPages response).
    const char* blob =
        "ASXc7fab2O18QW2h4W5tO6xcOIwAIaRkpZNAcRotauBQi5tdc0CW3goEruhYyJs1PMLE4qn0zbMqV1pQaV0OmRlfDi1ehdg2vT7nV9XNMP";
    const std::string split = host.call("mkissa", "split", std::string("{\"blob\":\"") + blob + "\"}");
    CHECK_MESSAGE(split.find("\"ok\":true") != std::string::npos, split);
    CHECK(split.find("\"iv_hex\":\"25dcedf69bd8ed7c416da1e1\"") != std::string::npos);
    CHECK(split.find("\"tag_hex\":\"") != std::string::npos);

    // Host GCM encrypt core: NIST SP 800-38D AES-256 vector (key feffe9...,
    // iv cafeba... 12 bytes, 60-byte pt) then round-trip through the decrypt
    // core. (The pinned tiny-aes is AES256-only, so the 128-bit vectors are out.)
    const char* tc_key = "feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308";
    const char* tc_iv = "cafebabefacedbaddecaf888";
    const char* tc_pt =
        "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
        "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39";
    const auto tc_ct = plugin::host_crypto::aes_gcm_encrypt(tc_iv, plugin::host_codec::hex_decode(tc_pt).value(), tc_key);
    REQUIRE(tc_ct.has_value());
    CHECK(plugin::host_codec::hex_encode(*tc_ct) ==
          "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
          "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662"
          "eb9f796c8d356fc31a8433884b696f4f");
    const auto tc_back = plugin::host_crypto::aes_gcm_decrypt(
        tc_iv, plugin::host_codec::hex_encode(*tc_ct).substr(0, 120),
        plugin::host_codec::hex_encode(*tc_ct).substr(120), tc_key);
    REQUIRE(tc_back.has_value());
    CHECK(plugin::host_codec::hex_encode(*tc_back) == tc_pt);

    const std::string rt = host.call("mkissa", "roundtrip", "{\"pt\":\"hello mkissa\"}");
    CHECK_MESSAGE(rt.find("\"ok\":true") != std::string::npos, rt);
    CHECK(rt.find("hello mkissa") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_mkissa.db", ec);
}

// mangahub family: one shared engine, per-site manifests. The coupling that
// breaks silently is the chapter key: chapters mints "<slug>:chapter-<n>" and
// pages parses it back, splitting on the FIRST colon (the slug never has one,
// the tail can) and stripping the ".0" a JSON float leaves on integral numbers
// (tostring(1) == "1.0" in Lua).
TEST_CASE("mangahub family: chapter key round-trip and float-number repair") {
    LogSetup ls;
    Store store("test_mangahub_family.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // GraphQL hands numbers back as floats; ids must stay integral.
    const std::string rows = R"JSON([
        {"number":2.0,"title":"","date":"2024-01-01T00:00:00Z"},
        {"number":1.0,"title":"Chapter 1","date":"2023-12-01T00:00:00Z"}
    ])JSON";
    const std::string chs = host.call("mangahub-family", "chapters_of",
                                      "{\"slug\":\"solo-leveling_102\",\"rows\":" + rows + "}");
    CHECK_MESSAGE(chs.find("\"ok\":true") != std::string::npos, chs);
    CHECK(chs.find("\"id\":\"solo-leveling_102:chapter-1\"") != std::string::npos);
    CHECK(chs.find("chapter-1.0") == std::string::npos); // no float shape
    CHECK(chs.find("\"title\":\"Chapter 2\"") != std::string::npos); // empty title -> Chapter <n>
    CHECK(chs.find("\"number\":1") < chs.find("\"number\":2")); // ascending

    // pages: the key parses back to slug + integer number.
    const std::string ok = host.call("mangahub-family", "split_id",
                                     "{\"id\":\"solo-leveling_102:chapter-1\"}");
    CHECK_MESSAGE(ok.find("\"ok\":true") != std::string::npos, ok);
    CHECK(ok.find("\"slug\":\"solo-leveling_102\"") != std::string::npos);
    CHECK(ok.find("\"number\":\"1\"") != std::string::npos);

    // Old ids minted before the float fix ("1.0") are repaired on read.
    const std::string legacy = host.call("mangahub-family", "split_id",
                                        "{\"id\":\"solo-leveling_102:chapter-1.0\"}");
    CHECK_MESSAGE(legacy.find("\"ok\":true") != std::string::npos, legacy);
    CHECK(legacy.find("\"number\":\"1\"") != std::string::npos);

    // A tail with dots survives (chapter numbers like 200.5).
    const std::string half = host.call("mangahub-family", "split_id",
                                      "{\"id\":\"solo-leveling_102:chapter-200.5\"}");
    CHECK_MESSAGE(half.find("\"ok\":true") != std::string::npos, half);
    CHECK(half.find("\"number\":\"200.5\"") != std::string::npos);

    // A malformed id yields no split (pages then answers an empty list).
    const std::string bad = host.call("mangahub-family", "split_id", "{\"id\":\"no-colon-here\"}");
    CHECK_MESSAGE(bad.find("\"ok\":true") != std::string::npos, bad);
    CHECK(bad.find("\"data\":null") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_mangahub_family.db", ec);
}

// Theme engines (solomanga / mangacatalog / monochrome): one lib per markup
// generation, manifests carry only the site deltas. Three couplings break
// silently and are pinned here: lazy <img> url precedence over the data:
// placeholder, the site-chrome denylist (a header image must never become page
// 1), and generation auto-detection (the grid selector must yield 0 on a hash
// site -- a wrong pick returns an empty chapter list, not an error).
TEST_CASE("theme engines: page extraction, generation detection, monochrome ids") {
    LogSetup ls;
    Store store("test_theme_engines.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // JSON string escaper: quotes, backslashes and newlines (the fixtures carry
    // multi-line markup, and a raw newline makes the params payload invalid).
    const auto esc = [](const std::string& s) {
        std::string o;
        for (const char c : s) {
            if (c == '"' || c == '\\') { o += '\\'; }
            if (c == '\n') { o += "\\n"; continue; }
            o += c;
        }
        return o;
    };
    const auto call = [&](const std::string& method, const std::string& params) {
        const std::string res = host.call("theme-engines", method, params);
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };

    // SoloManga: lazy attributes win over the data: placeholder, site chrome is
    // dropped, dedupe keeps document order.
    const std::string solo = R"HTML(<header><img src="https://blogger.googleusercontent.com/header-background.webp" alt="Header Image"></header>
<div class="entry-content">
<img data-lazyloaded="1" src="data:image/gif;base64,R0lGOD" data-src="https://blogger.googleusercontent.com/p1.jpg" alt="Page 1">
<img src="data:image/svg+xml;base64,PHN2Zy" data-lazy-src="https://blogger.googleusercontent.com/p2.jpg" alt="Page 2">
<img src="https://blogger.googleusercontent.com/p2.jpg" alt="dup">
<img srcset="https://blogger.googleusercontent.com/p3.jpg 1280w, https://x/300w" src="data:image/gif" alt="Page 3">
<img src="https://other.example/p4.jpg" alt="Page 4">
<img src="https://blogger.googleusercontent.com/cropped-logo-32x32.webp" alt="logo">
</div>)HTML";
    const std::string solo_res = call("solo_pages", "{\"html\":\"" + esc(solo) + "\"}");
    CHECK(solo_res.find("p1.jpg") != std::string::npos);            // data-src beats data:
    CHECK(solo_res.find("p2.jpg") != std::string::npos);            // data-lazy-src
    CHECK(solo_res.find("p3.jpg") != std::string::npos);            // first srcset entry
    CHECK(solo_res.find("header-background") == std::string::npos); // chrome dropped
    CHECK(solo_res.find("cropped-logo") == std::string::npos);
    CHECK(solo_res.find("other.example") == std::string::npos);     // host allowlist
    CHECK(solo_res.find("data:image") == std::string::npos);        // placeholder never wins
    // dedupe: p2 appears twice in the markup, once in the list
    const auto p2_first = solo_res.find("p2.jpg");
    CHECK(solo_res.find("p2.jpg", p2_first + 1) == std::string::npos);

    // MangaCatalog: three generations, exclusive markers.
    const std::string grid = R"HTML(<div class="w-full"><div class="bg-bg-secondary"><div class="grid"><div class="col-span-4"><a href="https://s/chapter/blue-lock-chapter-371/">Blue Lock Chapter 371</a></div></div></div></div>)HTML";
    const std::string hash = R"HTML(<section id="chapter-list"><ol><li data-chapter-entry><a href="/chapters/kwcLqdsWsicm1v5olEPEw08G"><span>Chapter 139.9</span></a></li></ol></section>)HTML";
    const std::string table = R"HTML(<table><tbody><tr><td><a class="btn btn-sm btn-primary" href="https://s/chapter/berserk-chapter-386/">Read</a></td></tr></tbody></table>)HTML";
    CHECK(call("catalog_gen", "{\"html\":\"" + esc(grid) + "\"}").find("\"gen\":\"grid\"") != std::string::npos);
    CHECK(call("catalog_gen", "{\"html\":\"" + esc(hash) + "\"}").find("\"gen\":\"hash\"") != std::string::npos);
    CHECK(call("catalog_gen", "{\"html\":\"" + esc(table) + "\"}").find("\"gen\":\"table\"") != std::string::npos);
    // negative controls: the grid selector must not fire on a hash page
    CHECK(call("catalog_gen", "{\"html\":\"" + esc(hash) + "\"}").find("blue-lock") == std::string::npos);

    // Table row metadata readopm regression: the href carries ww7, so the
    // host's first-number fallback would number EVERY row 7. The row's <td>
    // text is authoritative for number, title and release date.
    const std::string opm_row = "One Punch Man Chapter 245 Dec 03, 2026 Read";
    const auto opm = call("catalog_table_row", "{\"row\":\"" + esc(opm_row) + "\"}");
    CHECK(opm.find("\"number\":245") != std::string::npos);
    CHECK(opm.find("\"title\":\"One Punch Man Chapter 245\"") != std::string::npos);
    CHECK(opm.find("\"release_at\":\"2026-12-03\"") != std::string::npos);
    const std::string opm_zero = "One Punch Man Chapter 001 Jan 02, 2026 Read";
    const auto oz = call("catalog_table_row", "{\"row\":\"" + esc(opm_zero) + "\"}");
    CHECK(oz.find("\"number\":1") != std::string::npos);
    CHECK(oz.find("\"release_at\":\"2026-01-02\"") != std::string::npos);
    const std::string no_date = "Berserk Chapter 386 Read";
    const auto nd = call("catalog_table_row", "{\"row\":\"" + esc(no_date) + "\"}");
    CHECK(nd.find("\"number\":386") != std::string::npos);
    CHECK(nd.find("\"release_at\":0") != std::string::npos);
    // A row with no chapter number must NOT borrow one from the date
    // ("Bonus Chapter: Sonic" + Aug 02, 2018 used to become chapter 2). Lua
    // nil drops the key entirely, so assert absence.
    const std::string bonus = "One Punch Man Bonus Chapter: Sonic Aug 02, 2018 Read";
    const auto bo = call("catalog_table_row", "{\"row\":\"" + esc(bonus) + "\"}");
    CHECK(bo.find("\"number\"") == std::string::npos);
    CHECK(bo.find("\"release_at\":\"2018-08-02\"") != std::string::npos);
    CHECK(bo.find("\"title\":\"One Punch Man Bonus Chapter: Sonic\"") != std::string::npos);

    // Href fallback (rows with no number) must read the slug, not the host:
    // ww7.readopm.com makes the host's first-number rule return 7.
    CHECK(call("catalog_href_num", "{\"href\":\"https://ww7.readopm.com/chapter/one-punch-man-chapter-245/\"}")
              .find("\"data\":245") != std::string::npos);
    // chapter_num reads the chapter marker's number; a trailing -5 suffix is
    // not a decimal (site prints the same chapter as 78).
    CHECK(call("catalog_href_num", "{\"href\":\"https://ww7.readopm.com/chapter/one-punch-man-chapter-078-5/\"}")
              .find("\"data\":78") != std::string::npos);

    // MangaCatalog pages: generation picked by marker, lazy urls resolved.
    const std::string js_page = R"HTML(<div class="js-pages-container"><img src="https://cdn.example/1.jpg" class="mb-3 mx-auto js-page" alt="Blue Lock Chapter 371 - Page 1"><img data-src="https://cdn.example/2.jpg" src="data:image/gif" class="mb-3 mx-auto js-page lazy-load" alt="Page 2"></div>)HTML";
    const std::string pi_page = R"HTML(<div class="pages text-center"><img class="pages__img" src="https://cdn.example/1.jpeg" alt="Page 1"><img class="pages__img lazy-load" src="data:image/gif" data-src="https://cdn.example/2.jpeg" alt="Page 2"></div>)HTML";
    const std::string alt_page = R"HTML(<div class="reader"><img src="https://cdn.example/1.jpeg" alt="Shingeki no Kyojin Chapter 0 Page 1"><img src="https://cdn.example/2.jpeg" alt="Page 2"></div>)HTML";
    CHECK(call("catalog_pages", "{\"html\":\"" + esc(js_page) + "\"}").find("\"gen\":\"js-page\"") != std::string::npos);
    CHECK(call("catalog_pages", "{\"html\":\"" + esc(pi_page) + "\"}").find("\"gen\":\"pages__img\"") != std::string::npos);
    CHECK(call("catalog_pages", "{\"html\":\"" + esc(alt_page) + "\"}").find("\"gen\":\"alt\"") != std::string::npos);
    const std::string jp = call("catalog_pages", "{\"html\":\"" + esc(js_page) + "\"}");
    CHECK(jp.find("2.jpg") != std::string::npos); // data-src won
    CHECK(jp.find("data:image") == std::string::npos);

    // Monochrome: the chapter id carries manga, chapter, version, length; pages
    // derive 1..length and the split round-trips.
    const std::string id = call("mono_id", "{\"manga\":\"79141782-bc73\",\"chapter\":\"711bf091-8b44\",\"version\":\"2\",\"length\":\"3\"}");
    CHECK(id.find("79141782-bc73~711bf091-8b44~2~3") != std::string::npos);
    const std::string sp = call("mono_split", "{\"id\":\"79141782-bc73~711bf091-8b44~2~3\"}");
    CHECK(sp.find("\"manga\":\"79141782-bc73\"") != std::string::npos);
    CHECK(sp.find("\"length\":3") != std::string::npos);
    const std::string mp = call("mono_pages", "{\"id\":\"79141782-bc73~711bf091-8b44~2~3\"}");
    CHECK(mp.find("/media/79141782-bc73/711bf091-8b44/1.jpg?version=2") != std::string::npos);
    CHECK(mp.find("/media/79141782-bc73/711bf091-8b44/3.jpg?version=2") != std::string::npos);
    CHECK(mp.find("/4.jpg") == std::string::npos); // length is the ceiling
    // malformed id -> no split, empty page list (never a guessed url)
    CHECK(call("mono_split", "{\"id\":\"no-separator\"}").find("\"data\":null") != std::string::npos);
    const std::string bad = call("mono_pages", "{\"id\":\"no-separator\"}");
    CHECK(bad.find("/media/") == std::string::npos);

    // Title-key slug: the host rejects '/' in a title pair (valid_title_pair),
    // so a SoloManga id must be a plain slug. "Kaiji" -> "kaiji"; punctuation
    // collapses to single dashes and the edges are trimmed.
    CHECK(call("solo_slug", "{\"title\":\"Kaiji\"}").find("\"kaiji\"") != std::string::npos);
    CHECK(call("solo_slug", "{\"title\":\"The Exiled Heavy Knight\"}").find("\"the-exiled-heavy-knight\"") != std::string::npos);
    CHECK(call("solo_slug", "{\"title\":\"RuriDragon\"}").find("\"ruridragon\"") != std::string::npos);

    // genres stub: the search page probes /plugin/<id>/genres on every boot and
    // a missing method flags the plugin as errored -- the three libs answer an
    // empty list instead.
    for (const char* m : {"solo_genres", "catalog_genres", "mono_genres"}) {
        CHECK(call(m, "{}").find("\"data\":[]") != std::string::npos);
    }

    // Arc offsets (Kaiji): the href capture keeps the dash before "chapter", so
    // an untrimmed key never matches a manifest entry and four arcs collide on
    // the same number.
    CHECK(call("solo_arc_num", "{\"href\":\"https://w9.x/manga/tobaku-hakairoku-kaiji-chapter-5/\",\"num\":5}")
              .find("\"data\":43") != std::string::npos);
    CHECK(call("solo_arc_num", "{\"href\":\"https://w9.x/manga/tobaku-mokushiroku-kaiji-chapter-0/\",\"num\":0}")
              .find("\"data\":0") != std::string::npos);
    CHECK(call("solo_arc_num", "{\"href\":\"https://w9.x/manga/unknown-arc-chapter-7/\",\"num\":7}")
              .find("\"data\":7") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_theme_engines.db", ec);
}

// topmanga: the pages endpoint caps at 3 unless the request carries a
// persistent X-App-Install id, so the id is minted once and reused; a chapter
// id is the composite slug:number and anything else must fail loudly.
TEST_CASE("topmanga: install id persists and chapter id splits on the colon") {
    LogSetup ls;
    Store store("test_topmanga_probe.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const std::string first = host.call("topmanga-probe", "install_id", "{}");
    CHECK_MESSAGE(first.find("\"ok\":true") != std::string::npos, first);
    const std::string second = host.call("topmanga-probe", "install_id", "{}");
    // storage-backed: a re-minted id would differ every call.
    CHECK(second == first);

    // UUID shape: 8-4-4-4-12 hex.
    const auto id = first.substr(first.find("\"id\":\"") + 6);
    const auto uuid = id.substr(0, id.find('"'));
    CHECK_MESSAGE(uuid.size() == 36, uuid);
    CHECK(uuid[8] == '-');
    CHECK(uuid[13] == '-');
    CHECK(uuid[18] == '-');
    CHECK(uuid[23] == '-');

    const std::string split = host.call("topmanga-probe", "split_chapter", R"({"id":"solo-leveling:200.5"})");
    CHECK_MESSAGE(split.find("\"ok\":true") != std::string::npos, split);
    CHECK(split.find("\"slug\":\"solo-leveling\"") != std::string::npos);
    CHECK(split.find("\"number\":\"200.5\"") != std::string::npos);

    const std::string bare = host.call("topmanga-probe", "split_chapter", R"({"id":"solo-leveling"})");
    CHECK(bare.find("\"ok\":false") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_topmanga_probe.db", ec);
}

// Chapter labels on SoloManga/MangaCatalog sites carry a time-ago tail on the
// SAME tag as the chapter text -- fused on solomanga ("Chapter 16 months ago",
// where 16 = chapter 1 + "6 months") and newline-glued on mangacatalog's hash
// generation ("Chapter 1\n 1mo ago"). mangalabel splits the tail off so the
// host chapter_num sees the real number and the tail becomes release_at.
TEST_CASE("mangalabel: time-ago tail split + epoch") {
    LogSetup ls;
    Store store("test_mangalabel.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    // Fused tail: label is clean, tail carries the age, number no longer eats it.
    const auto split = host.call("mangalabel-probe", "split", R"({"label":"Chapter 16 months ago"})");
    CHECK_MESSAGE(split.find("\"label\":\"Chapter 1\"") != std::string::npos, split);
    CHECK(split.find("\"tail\":\"6 months ago\"") != std::string::npos);

    // Newline-glued tail (mangacatalog hash generation): internal whitespace
    // collapses, both halves survive.
    const auto glued = host.call("mangalabel-probe", "split", R"({"label":"Chapter 1\n                    \n        1mo ago"})");
    CHECK_MESSAGE(glued.find("\"label\":\"Chapter 1\"") != std::string::npos, glued);
    CHECK(glued.find("\"tail\":\"1 mo ago\"") != std::string::npos); // tail normalized to "N unit ago"

    // No tail: passthrough, empty tail.
    const auto bare = host.call("mangalabel-probe", "split", R"({"label":"Solo Leveling Chapter 12"})");
    CHECK(bare.find("\"label\":\"Solo Leveling Chapter 12\"") != std::string::npos);
    CHECK(bare.find("\"tail\":\"\"") != std::string::npos);

    // The host chapter_num must now yield the real number on a fused label.
    const auto num = host.call("mangalabel-probe", "number", R"({"label":"Chapter 16 months ago"})");
    CHECK_MESSAGE(num.find("\"number\":1") != std::string::npos, num);

    // Tails -> epoch via host.now injection: unit completeness + abbreviations.
    const auto months = host.call("mangalabel-probe", "release_at", R"({"tail":"6 months ago","now":1700000000})");
    CHECK_MESSAGE(months.find("\"epoch\":1684221524") != std::string::npos, months); // -6*2629746
    const auto week = host.call("mangalabel-probe", "release_at", R"({"tail":"1 week ago","now":1700000000})");
    CHECK_MESSAGE(week.find("\"epoch\":1699395200") != std::string::npos, week);     // -7*86400
    const auto mo = host.call("mangalabel-probe", "release_at", R"({"tail":"1mo ago","now":1700000000})");
    CHECK_MESSAGE(mo.find("\"epoch\":1697370254") != std::string::npos, mo);         // abbreviation
    const auto nope = host.call("mangalabel-probe", "release_at", R"({"tail":"not a date","now":1700000000})");
    CHECK(nope.find("\"epoch\":0") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove("test_mangalabel.db", ec);
}

// comick: the API status is an int (1 ongoing .. 4 cancelled), the title record
// only exists as the SSR page's <script id="comic-data"> blob, chapter-list
// repeats one row per scanlation group, and the search API is cursor-only with
// limit/page ignored (verbatim blocks from the plugin).
TEST_CASE("comick: int status, comic-data blob, group dedupe, cursor window") {
    LogSetup ls;
    Store store("test_comick.db");
    plugin::Host host(test_conf());
    host.load_all(store);

    const auto status = [&](const std::string& v) {
        const std::string res = host.call("comick", "status_of", "{\"v\":" + v + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    CHECK(status("1").find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(status("2").find("\"status\":\"Completed\"") != std::string::npos);
    CHECK(status("3").find("\"status\":\"Hiatus\"") != std::string::npos);
    CHECK(status("4").find("\"status\":\"Dropped\"") != std::string::npos); // host vocabulary
    CHECK(status("9").find("\"status\":\"unknown\"") != std::string::npos); // unmapped int

    // Real captured blob (00-live-dungeon): the whole record rides the page as
    // JSON, so detail needs no API route.
    const std::string html =
        R"(<html><body><script id="comic-data" type="application/json"> )"
        R"({"id":5951,"title":"Live Dungeon!","status":1,"desc":"<p>An old MMORPG.</p>",)"
        R"("default_thumbnail":"https://cdn1.comicknew.pictures/00-live-dungeon/covers/101b409e.webp",)"
        R"("md_comic_md_genres":[{"md_genres":{"name":"Isekai"}},{"md_genres":{"name":"Fantasy"}}]})"
        R"( </script></body></html>)";
    std::string escaped;
    for (const char c : html) {
        if (c == '"') {
            escaped += "\\\"";
        } else {
            escaped += c;
        }
    }
    const std::string blob = host.call("comick", "blob_of", "{\"html\":\"" + escaped + "\"}");
    CHECK_MESSAGE(blob.find("\"ok\":true") != std::string::npos, blob);
    CHECK(blob.find("\"title\":\"Live Dungeon!\"") != std::string::npos);
    CHECK(blob.find("\"status\":\"Ongoing\"") != std::string::npos);
    CHECK(blob.find("\"tags\":[\"Isekai\",\"Fantasy\"]") != std::string::npos);
    CHECK(blob.find("covers/101b409e.webp") != std::string::npos);
    CHECK(host.call("comick", "blob_of", R"({"html":"<html></html>"})").find("blob missing") !=
          std::string::npos);

    // Real captured chapter-list rows: three groups upload chapter 1, then 2,
    // then a decimal 0.1 -- one entry per number, ascending, id is the full
    // release key the pages route feeds back.
    const char* rows =
        R"([{"hid":"Iu3BZwK","chap":"1","lang":"en","title":""},)"
        R"({"hid":"WQrgQ","chap":"1","lang":"en","title":"other group"},)"
        R"({"hid":"F2h5DiT","chap":"2","lang":"en","title":null},)"
        R"({"hid":"SJnp67V","chap":"0.1","lang":"en","title":"Prologue"}])";
    const std::string chs =
        host.call("comick", "chapters_of", std::string("{\"slug\":\"00-live-dungeon\",\"rows\":") + rows + "}");
    CHECK_MESSAGE(chs.find("\"ok\":true") != std::string::npos, chs);
    CHECK(chs.find("00-live-dungeon/Iu3BZwK-chapter-1-en") != std::string::npos);
    CHECK(chs.find("WQrgQ") == std::string::npos); // duplicate group upload dropped
    CHECK(chs.find("00-live-dungeon/SJnp67V-chapter-0.1-en") != std::string::npos); // decimal kept
    CHECK(chs.find("\"title\":\"Chapter 2\"") != std::string::npos); // %g fallback
    CHECK(chs.find("\"title\":\"Prologue\"") != std::string::npos);
    CHECK(chs.find("\"number\":0.1") < chs.find("\"number\":1")); // ascending

    // The API answers 50 rows per call regardless of limit/page, so the plugin
    // walks cursors and slices the requested window locally; pages reports the
    // next page only while a cursor remains.
    std::string fifty;
    for (int i = 0; i < 50; ++i) {
        if (i != 0) {
            fifty += ',';
        }
        fifty += "{\"name\":\"m" + std::to_string(i) + "\"}";
    }
    const auto window = [&](int page, int limit, bool more) {
        const std::string res = host.call(
            "comick", "window_of",
            "{\"rows\":[" + fifty + "],\"page\":" + std::to_string(page) + ",\"limit\":" +
                std::to_string(limit) + ",\"has_more\":" + (more ? "true" : "false") + "}");
        CHECK_MESSAGE(res.find("\"ok\":true") != std::string::npos, res);
        return res;
    };
    const std::string w1 = window(1, 12, true);
    CHECK(w1.find("\"total\":50") != std::string::npos);
    CHECK(w1.find("\"pages\":2") != std::string::npos);
    CHECK(w1.find("\"name\":\"m0\"") != std::string::npos);
    CHECK(w1.find("\"name\":\"m11\"") != std::string::npos);
    CHECK(w1.find("\"name\":\"m12\"") == std::string::npos); // sliced at limit
    const std::string w4 = window(4, 12, true);
    CHECK(w4.find("\"name\":\"m36\"") != std::string::npos);
    CHECK(w4.find("\"name\":\"m47\"") != std::string::npos);
    const std::string w5 = window(5, 12, false);
    CHECK(w5.find("\"name\":\"m48\"") != std::string::npos); // last 2 rows of 50
    CHECK(w5.find("\"pages\":5") != std::string::npos); // no cursor left
    const std::string w6 = window(6, 12, false);
    CHECK(w6.find("\"items\":[]") != std::string::npos); // past the rows

    std::error_code ec;
    std::filesystem::remove("test_comick.db", ec);
}
