#pragma once

/** \file fetch.hpp
 *  \brief The single synchronous fetch gate: one option block, one engine
 *  chosen by [fetch] engine (wreq | curl | rci, change fetch-rci-engine). */

#include <cstdint>

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fetch {

/** \brief One outbound request. Empty profile => the engine default (D4). */
struct Request {
    std::string url;
    long timeout_ms = 30000;
    std::string profile;
    std::string method = "GET";
    std::string body;
    std::string accept_header;
    std::string ua_header;
    std::vector<std::pair<std::string, std::string>> headers;
    // Per-plugin jar path; host-owned Netscape file (D3).
    std::string cookie_jar;
    // true: skip emulation entirely (no browser fingerprint).
    bool plain = false;
    // Per-plugin profile pin from the manifest; wins over `profile`.
    std::string tls_profile;
    bool follow_redirects = true; // wreq follows up to 5; kept for callers
    bool no_retry = false;        // transport failure fails once (dead image hosts)
    std::int64_t max_body = 0;    // 0 = untruncated
    // Per-plugin engine pin (manifest/config.json); empty = [fetch] engine.
    std::string engine;
};

/** \brief Transfer outcome; error non-empty means no response at all. */
struct Result {
    long status = 0;
    std::string body;
    std::map<std::string, std::string> headers; // keys lowercased, last wins
    std::string error;
};

/** \brief Loopback-url check for the proxy exemption (change browser-host D6):
 *  the local MCP daemon must never ride the host-wide proxy. Host = whatever
 *  sits between scheme:// and the first /?#, v6 brackets kept then stripped,
 *  port ignored. */
inline bool is_loopback_url(std::string_view url) {
    const auto scheme = url.find("://");
    if (scheme == std::string_view::npos) {
        return false;
    }
    url.remove_prefix(scheme + 3);
    const auto path = url.find_first_of("/?#");
    if (path != std::string_view::npos) {
        url = url.substr(0, path);
    }
    if (!url.empty() && url.front() == '[') { // [::1]:8890
        const auto close = url.find(']');
        if (close != std::string_view::npos) {
            url = url.substr(1, close - 1);
        }
    } else {
        const auto colon = url.find(':');
        if (colon != std::string_view::npos) {
            url = url.substr(0, colon);
        }
    }
    return url == "127.0.0.1" || url == "::1" || url == "localhost";
}

/** \brief Execute \p req through the one engine. */
Result sync(const Request& req, const std::string& proxy);

} // namespace fetch
