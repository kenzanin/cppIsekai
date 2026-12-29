#pragma once

#include "core/cache/slug.hpp"
#include "core/config/config.hpp"
#include "transport/http/http.hpp"
#include "transport/http/crow_log.hpp"
#include "core/browser/chrome.hpp"
#include "core/log/log.hpp"
#include "core/plugin/plugin.hpp"
#include "core/store/store.hpp"
#include "core/update/scheduler.hpp"

#include <CLI/CLI.hpp> // system 2.7.2: flag parsing
#include <BS_thread_pool.hpp>
#include <backward.hpp> // xrepo, header-only profile: crash-trace handler

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <thread>
