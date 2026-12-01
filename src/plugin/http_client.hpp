#pragma once

/** \file http_client.hpp
 *  \brief Plugin-side seam over the fetch gate: the runtimes keep the
 *  positional signature, the gate owns every curl detail (change fetch-gate
 *  task 1.1; the machinery moved verbatim to src/fetch/). */

#include "fetch/fetch.hpp"
#include "fetch/fetch_tlsclient.hpp" // tls-client snake_case keys are valid profiles too
#include "plugin/fetch_defaults.hpp"

#include <filesystem>
#include <spdlog/spdlog.h>
#include <string>
#include <utility>
#include <vector>

namespace plugin {

/** \brief The gate result, unchanged for the runtimes. */
using FetchResult = fetch::Result;

/** \brief Positional adapter: assembles a fetch::Request and runs it. The
 *  profile threads straight through; task 1.2 adds the live default there. */
FetchResult fetch_sync(const std::string& url, long timeout_ms, const std::string& profile, const std::string& method,
                       const std::string& body, const std::string& accept_header, const std::string& ua_header,
                       const std::vector<std::pair<std::string, std::string>>& extra_headers, const std::string& proxy,
                       const std::string& cookie_jar = {}, bool plain = false,
                       const FetchDefaults* defaults = nullptr);

/** \brief Unknown-target guard (task 1.2): empty => live default; a target
 *  the linked libs do not know => warn and fall back (the request runs). */
inline std::string checked_profile(std::string want, const std::string& live_default) {
    if (want.empty()) {
        want = live_default;
    }
    if (want.empty()) {
        want = "chrome116";
    }
    if (want == "lightpanda" || want == "obscura") {
        return want; // headless-renderer engines (fetch::sync rendered_fetch)
    }
    if (!fetch::is_known_target(want) && fetch::tlsclient_profile(want) != want) {
        spdlog::warn("[fetch] unknown profile '{}' -> using '{}'", want, live_default);
        want = live_default.empty() ? "chrome116" : live_default;
    }
    return want;
}

/** \brief Per-plugin cookie-jar path (task 2.1): <base>/<id>.cookies.txt
 *  (the default base data/plugin-state), the dir created on first use; a dir
 *  failure warns and the request still proceeds (curl tolerates a missing
 *  jar file, it just starts an empty engine). The base overrides for tests. */
inline std::string cookie_jar_path(const std::string& id, const std::string& base = "data/plugin-state") {
    std::error_code ec;
    std::filesystem::create_directories(base, ec);
    if (ec) {
        spdlog::warn("[plugin:{}] cookie state dir unavailable: {}", id, ec.message());
    }
    return base + "/" + id + ".cookies.txt";
}

/** \brief The live default-profile cell type itself is plugin::LiveProfile
 *  (plugin.hpp); the runtimes receive it from the Host. */

} // namespace plugin
