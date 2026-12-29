#pragma once

/** \file chrome_internal.hpp
 *  \brief Seams between browser backend TUs. */

#include "cdp/CDP.hpp"
#include "core/browser/chrome.hpp"

#include <glaze/glaze.hpp>

#include <string>

namespace browser {

/** Working page owned by launch(); nullptr before boot / after teardown. */
cdp::quick::QuickPage* page();
bool alive();
bool boot_locked(std::string* err);
bool relaunch(std::string* err);
std::string arg_str(const glz::generic& args, const char* key);
int nav_timeout_ms();
/** Stamp the last plugin call so the idle reaper knows when Chrome went quiet. */
void touch();

const Config& config();
bool use_browse();

/** browse backend (anomalyco/browse relay). */
std::string browse_call(const std::string& tool, const std::string& args_json, std::string* err);
void browse_shutdown();

} // namespace browser
