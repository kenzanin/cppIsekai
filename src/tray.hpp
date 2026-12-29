#pragma once

/** \brief System-tray presence for the daemon (vendored Soundux/traypp).
 *
 * Spawns one detached UI thread owning the gtk/appindicator loop. Every string
 * and toggle (icon, title, status row, the three menu entries) comes from the
 * config registry's [tray] section; nothing user-visible is hardcoded here.
 * Menu: status label, Open Reader (xdg-open), Open Desktop UI (execs [tray]
 * dgui_path, skipped when empty or missing), Restart, Quit (raise SIGTERM ->
 * the same graceful path crow's handler already runs: serve() returns,
 * scheduler and browser shut down in main). No DISPLAY / no appindicator =>
 * warn + no tray, the daemon runs exactly as before. ponytail: no stop/join --
 * the process teardown reaps it; a hot restart of the tray needs a quit flag
 * + join.
 */

#ifndef CPP_ISEKAI_TRAY_HPP
#define CPP_ISEKAI_TRAY_HPP

#include <spdlog/spdlog.h>

#include "core/assets/assets.hpp"
#include "core/config/config.hpp"

#include <atomic>
#include <csignal>
#include <filesystem>
#include <functional>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h> // fork/exec/raise/getcwd
#include <sys/wait.h> // waitpid: reap the detached child's first fork

#if defined(__linux__) && !defined(CPP_ISEKAI_NO_TRAY)
#define CPP_ISEKAI_TRAY 1
// not <tray.hpp>: -Isrc precedes the vendored include dir, that name is this file
#include <components/button.hpp>
#include <components/label.hpp>
#include <components/separator.hpp>
#include <core/linux/tray.hpp>
#endif

namespace tray {

inline std::atomic<bool> restart_requested{false}; // set by the tray, consumed in main

namespace detail {

// Detach a child from the gtk callback thread: double-fork so the daemon
// exit cannot take the spawned process with it, and the immediate child is
// reaped here -- a single fork leaves a zombie under the daemon until it dies.
inline void detach(const std::function<void()>& child) {
    const pid_t pid = fork();
    if (pid == 0) {
        setsid();
        if (pid_t pid2 = fork(); pid2 == 0) {
            for (int fd = 3; fd < 64; ++fd) close(fd); // drop inherited listen fd etc,
            // else run-cppIsekai's kill-holders sees this sh as an :8090 holder
            child();
            _exit(127);
        }
        _exit(0);
    }
    if (pid > 0) {
        waitpid(pid, nullptr, 0);
    }
}

inline void spawn(const std::string& cmd) {
    detach([cmd] { execlp("/bin/sh", "sh", "-c", cmd.c_str(), static_cast<char*>(nullptr)); });
}

} // namespace detail

/** \brief Absolute, existing path for [tray] dgui_path, or "" when the knob is
 *  empty or the file is not there (relative paths resolve against the cwd, which
 *  is the repo root for `./run-cppIsekai.sh`). */
inline std::string resolve_dgui(const std::string& path) {
    if (path.empty()) {
        return {};
    }
    std::error_code ec;
    std::filesystem::path p = std::filesystem::absolute(path, ec);
    if (ec || !std::filesystem::exists(p, ec)) {
        spdlog::warn("tray: [tray] dgui_path={} not found, no Desktop UI entry", path);
        return {};
    }
    return p.string();
}

inline void start(const config::Config& cfg) {
#if defined(CPP_ISEKAI_TRAY)
    // "1" (or unset via the registry default) shows the tray; anything else
    // keeps it off without touching the rest of the daemon.
    if (cfg.tray_enabled != "1" && cfg.tray_enabled != "true") {
        spdlog::info("tray: disabled by config [tray] enabled={}", cfg.tray_enabled);
        return;
    }
    // XFCE's systray host resolves IconName through the icon theme, so a relative
    // path ("assets/tray.png") looks like a missing theme name and the item comes
    // up blank; an absolute path is loaded straight from file. Wayland hosts took
    // the relative form, hence "works on Wayland, invisible on X11".
    // [assets] memory mode exposes the icon through a temp file (GTK needs a
    // real path); disk mode keeps the configured absolute path.
    std::error_code ec;
    std::string icon = assets::icon_path(cfg.tray_icon).string();
    std::thread([port = cfg.port, icon, title = cfg.tray_title, label = cfg.tray_label,
                 open_label = cfg.tray_open_label, restart_label = cfg.tray_restart_label,
                 stop_label = cfg.tray_stop_label, dgui_label = cfg.tray_dgui_label,
                 dgui = resolve_dgui(cfg.tray_dgui_path)] {
        try {
            const std::string base = "http://127.0.0.1:" + std::to_string(port);
            // {port} in the status row is the only place the port is formatted.
            const std::string port_s = std::to_string(port);
            std::string status = label;
            for (std::size_t at = status.find("{port}"); at != std::string::npos;
                 at = status.find("{port}", at + port_s.size())) {
                status.replace(at, 6, port_s);
            }
            Tray::Tray t{title, icon};
            t.addEntry(Tray::Label(status));
            t.addEntry(Tray::Separator());
            t.addEntry(Tray::Button(open_label, [base] {
                detail::detach([base] { execlp("xdg-open", "xdg-open", base.c_str(), static_cast<char*>(nullptr)); });
            }));
            if (!dgui.empty()) {
                // execl (not sh): the path is config text, so no shell quoting to get wrong.
                t.addEntry(Tray::Button(dgui_label, [dgui, base] {
                    detail::detach(
                        [dgui, base] { execl(dgui.c_str(), dgui.c_str(), base.c_str(), static_cast<char*>(nullptr)); });
                }));
            }
            t.addEntry(Tray::Button(restart_label, [] {
                // flag + graceful TERM; main spawns the respawn after teardown
                // (fork from the gtk thread raced the exit and flaked)
                restart_requested.store(true);
                raise(SIGTERM);
            }));
            t.addEntry(Tray::Button(stop_label, [] { raise(SIGTERM); }));
            t.run(); // blocking gtk loop; ends when the appindicator dies
            spdlog::info("tray: closed");
        } catch (const std::exception& e) {
            spdlog::warn("tray disabled: {}", e.what()); // headless/no indicator
        }
    }).detach();
    spdlog::info("tray: started");
#else
    static_cast<void>(cfg); // built without tray support: nothing reads it
#endif
}

} // namespace tray

#endif // CPP_ISEKAI_TRAY_HPP
