#include "cdp/CDP.hpp"
#include <glaze/glaze.hpp>
#include "core/browser/chrome.hpp"
#include "core/browser/chrome_internal.hpp"

#include "core/browser/cloexec.hpp"

#include "spdlog/spdlog.h"

#include <chrono>
#include <memory>
#include <sstream>
#include <string>

namespace browser {

Config s_cfg;
std::string s_command;                     // configure(); empty = auto-discover
std::string s_args;                        // space-split -> additionalFlags
bool s_headless = true;                    // [chrome] headless, "0" = headed (xvfb)
std::unique_ptr<cdp::quick::QuickBrowser> s_browser;
// The one working page; owned by s_browser, recreated on relaunch.
cdp::quick::QuickPage* s_page = nullptr;

cdp::quick::QuickPage* page() { return s_page; }
bool s_dead = false;                       // give-up flag: fail fast post-incident
std::chrono::steady_clock::time_point s_last_recover{};
std::chrono::steady_clock::time_point s_last_used{}; // touch(); idle reaper reads it
constexpr auto kRecoverCooldown = std::chrono::seconds(3);
constexpr int kNavTimeoutMs = 45000;
int nav_timeout_ms() { return kNavTimeoutMs; }
// Evaluate promises get 60 s inside the vendored eval (awaitPromise path);
// every other command uses the lib default. Revisit when a harvest outgrows it.

void touch() { s_last_used = std::chrono::steady_clock::now(); }

bool shutdown_if_idle(int idle_seconds);

/** \brief True when the browser process + page still answer. */
bool alive() {
    return s_browser != nullptr && s_page != nullptr;
}

void teardown() {
    if (s_page != nullptr && s_browser != nullptr) {
        // A wrapper command (scripts/chrome-xvfb) double-forks, so the child we
        // own is only the wrapper: ask Chrome itself to quit, or the tree
        // outlives us as an orphan holding the temp profile and the port fd.
        try {
            s_page->client().Browser.close();
        } catch (...) { // best-effort: reset() below still kills a direct child
        }
    }
    s_page = nullptr;
    if (s_browser) {
        s_browser.reset(); // killOnDestruct stops the child; temp profile cleaned
    }
}

/** \brief (Re)spawn Chrome and open the working page. Caller holds mutex. */
bool launch(std::string* err) {
    cdp::ChromeLaunchOptions opts;
    opts.headless = s_headless;
    opts.disableGpu = true;
    opts.tempProfilePrefix = "cppisekai_chrome_";
    if (!s_command.empty()) {
        opts.customChromePath = s_command;
        opts.preferredChannel = cdp::ChromeChannel::Custom; // custom path honored only under Custom
    }
    // [chrome] args: space-split; chromium flags carry no embedded spaces.
    std::istringstream iss(s_args);
    for (std::string flag; iss >> flag;) {
        opts.additionalFlags.push_back(flag);
    }
    // 60 s evaluate cap lives in the vendored QuickPage::eval (awaitPromise);
    // ponytail: raise there if a harvest ever outgrows it.
    cloexec_all(); // else the xvfb wrapper inherits our listen fd (see the header)
    auto br = cdp::quick::launch(opts);
    if (!br) {
        if (err != nullptr) {
            *err = "chrome launch failed" + (br.error.empty() ? "" : ": " + br.error);
        }
        return false;
    }
    s_browser = std::move(br.browser);
    auto page = s_browser->newPage("about:blank");
    if (!page) {
        teardown();
        if (err != nullptr) {
            *err = "chrome page open failed" + (page.error.empty() ? "" : ": " + page.error);
        }
        return false;
    }
    s_page = page.page;
    // comix's router bounces HeadlessChrome UAs off title pages (2026-11-17 tomy2x build);
    // present as normal Chrome for every navigation.
    std::string ua = s_page->evalString("navigator.userAgent");
    const std::string kHc = "HeadlessChrome";
    if (auto p = ua.find(kHc); p != std::string::npos) {
        ua.replace(p, kHc.size(), "Chrome");
        s_page->client().Emulation.setUserAgentOverride(ua, "", "");
        spdlog::info("browser: ua override -> {}", ua);
    }
    // Permanent console funnel: page exceptions land in our log at debug.
    page.page->client().Runtime.enable();
    page.page->client().connection().onEvent("Runtime.exceptionThrown", [](const cdp::CDPEvent& ev) {
        std::string desc = "?";
        if (auto* d = ev.params.find("exceptionDetails")) {
            if (auto* x = d->find("exception")) {
                if (auto* t = x->find("description")) desc = t->asString();
            }
            if (desc == "?") {
                if (auto* t = d->find("text")) desc = t->asString();
            }
        }
        spdlog::debug("[browser] page exception: {}", desc.substr(0, 300));
    });
    return true;
}

/** \brief One relaunch attempt per incident (cooldown kept from D13). */
 bool relaunch(std::string* err) {
    if (s_dead) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - s_last_recover < kRecoverCooldown) {
        return false; // mid-incident: no relaunch storm
    }
    s_last_recover = now;
    teardown();
    if (!launch(err)) {
        s_dead = true;
        spdlog::error("browser: chrome relaunch failed, giving up: {}", err ? *err : "");
        return false;
    }
    spdlog::warn("browser: chrome relaunched");
    return true;
}

/** \brief args[key] as string (glaze generic); empty when absent. */
std::string arg_str(const glz::generic& args, const char* key) {
    if (!args.is_object()) {
        return {};
    }
    auto& obj = args.get_object();
    const auto it = obj.find(key);
    if (it == obj.end() || !it->second.is_string()) {
        return {};
    }
    return it->second.get_string();
}


std::mutex& mutex() {
    static std::mutex m;
    return m;
}

const Config& config() { return s_cfg; }
bool use_browse() { return s_cfg.backend == "browse"; }

void configure(Config cfg) {
    std::lock_guard lock(mutex());
    s_cfg = std::move(cfg);
    s_command = s_cfg.chrome_command;
    s_args = s_cfg.chrome_args;
    s_headless = s_cfg.chrome_headless != "0"; // empty/1 => headless, "0" => headed (xvfb)
    s_dead = false;
}

/** \brief (Re)spawn Chrome and open the working page. Caller holds mutex. */
bool boot_locked(std::string* err);

bool boot(std::string* err) {
    std::lock_guard lock(mutex());
    return boot_locked(err);
}

/** \brief boot() without the lock; call() already holds it. */
bool boot_locked(std::string* err) {
    if (use_browse()) {
        return true; // browse relay is lazy per call
    }
    if (alive()) {
        return true; // idempotent
    }
    s_dead = false;
    if (!launch(err)) {
        s_dead = true;
        return false;
    }
    spdlog::info("browser: ready ({})", s_command.empty() ? "auto-discovered" : s_command);
    return true;
}


/** \brief Stop Chrome when it has served nothing for \p idle_seconds.
 *  Non-blocking: try_lock, so a live harvest (up to 45 s nav) is never queued
 *  behind the reaper. Returns true when a child was actually stopped. */
bool shutdown_if_idle(int idle_seconds) {
    std::unique_lock lock(mutex(), std::try_to_lock);
    if (!lock.owns_lock() || use_browse() || !alive() || idle_seconds <= 0) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();
    if (s_last_used != std::chrono::steady_clock::time_point{} &&
        now - s_last_used < std::chrono::seconds(idle_seconds)) {
        return false;
    }
    teardown(); // next call() boots it again on demand
    s_dead = false;
    spdlog::info("browser: idle {}s, chrome stopped", idle_seconds);
    return true;
}

void shutdown() {
    std::lock_guard lock(mutex());
    if (use_browse()) {
        browse_shutdown();
        return;
    }
    teardown();
    s_dead = false;
}

} // namespace browser
