#pragma once

/** \file crow_log.hpp
 *  \brief Crow's log handler -> spdlog bridge, plus the level mapping.
 *  Transport-side adapter: the log sinks themselves stay core (log.hpp). */

#include <spdlog/spdlog.h>

#include <crow/logging.h>

// Crow -> spdlog: one handler, crow message bodies become plain records on
// the default logger -- same pattern, same sinks, same file, same level knob.
// Levels map 1:1; crow has no trace, so spdlog trace clamps to debug.
class CrowSpdlogHandler : public crow::ILogHandler {
public:
    void log(const std::string& message, crow::LogLevel level) override {
        switch (level) {
            case crow::LogLevel::Debug:
                spdlog::debug("{}", message);
                break;
            case crow::LogLevel::Info:
                spdlog::info("{}", message);
                break;
            case crow::LogLevel::Warning:
                spdlog::warn("{}", message);
                break;
            case crow::LogLevel::Error:
                spdlog::error("{}", message);
                break;
            case crow::LogLevel::Critical:
                spdlog::critical("{}", message);
                break;
        }
    }
};

// The one [log level] knob gates both stream owners; 'off' quiets crow too
// (spdlog's logger gate does the actual silencing, crow just stops composing).
inline crow::LogLevel crow_log_level(spdlog::level::level_enum level) {
    using sl = spdlog::level::level_enum;
    switch (level) {
        case sl::trace:
        case sl::debug:
            return crow::LogLevel::Debug;
        case sl::info:
            return crow::LogLevel::Info;
        case sl::warn:
            return crow::LogLevel::Warning;
        case sl::err:
            return crow::LogLevel::Error;
        case sl::critical:
            return crow::LogLevel::Critical;
        default:
            return crow::LogLevel::Critical;
    }
}
