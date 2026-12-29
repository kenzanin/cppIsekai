#pragma once

/** \file chrome.hpp
 *  \brief Browser backend for host.browser.call().
 *
 *  Backends:
 *  - chrome (default): app-local headless Chrome driven over CDP by vendored
 *    cdp-cpp. Launches a temp-profile Chrome process.
 *  - browse: drives the user's running Chrome session via anomalyco/browse
 *    relay HTTP API (127.0.0.1:19988). No local browser process is launched.
 *
 *  Lifecycle: configure() selects backend; boot() ensures chrome backend is
 *  ready (no-op for browse); call() dispatches tool calls under one mutex;
 *  shutdown() stops owned resources.
 */

#include <mutex>
#include <string>

namespace browser {

struct Config {
    std::string backend = "chrome";      // chrome | browse
    // chrome backend
    std::string chrome_command;
    std::string chrome_args;
    std::string chrome_headless = "1";
    // browse backend (anomalyco/browse relay)
    std::string browse_endpoint = "http://127.0.0.1:19988";
    std::string browse_token_file; // empty => ~/.local/share/browse/relay-token
};

/** \brief The one browser mutex. Serializes every call and every lifecycle
 *  op, so a harvest is never interleaved. */
std::mutex& mutex();

/** \brief Backend configuration. Call before boot(). */
void configure(Config cfg);
/** \brief Convenience: configure local Chrome/CDP backend. */
inline void configure(std::string command, std::string args = "", const std::string& headless = "1") {
    Config c;
    c.backend = "chrome";
    c.chrome_command = std::move(command);
    c.chrome_args = std::move(args);
    c.chrome_headless = headless;
    configure(std::move(c));
}

/** \brief Ensure backend is ready. chrome: spawns/attaches Chrome.
 *  browse: no-op (lazy on first call). */
bool boot(std::string* err);

/** \brief Plugin tool call. Tools: "goto" {url}, "evaluate" {script},
 *  "wait" {expression, timeout_ms}, "seed-jar" {plugin, domain}.
 *  Empty string + \p err set on failure. Thread-safe. */
std::string call(const std::string& tool, const std::string& args_json, std::string* err = nullptr);

/** \brief Stop owned resources (chrome child / browse tab). Safe pre/post boot. */
void shutdown();

/** \brief Stop Chrome after \p idle_seconds without a call (0 = never).
 *  browse backend: no-op. */
bool shutdown_if_idle(int idle_seconds);

} // namespace browser
