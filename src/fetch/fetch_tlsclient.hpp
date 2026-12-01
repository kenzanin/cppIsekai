#pragma once

#include <string>
#include <string_view>

#include "fetch/fetch.hpp" // Family, family_of

namespace fetch {

/** \brief Curl profile string -> tls-client `MappedTLSClients` key
 *  (bogdanfinn/tls-client v1.18.1). Exact snake_case keys pass through so a
 *  plugin can pick any of the 86 profiles; legacy curl-style names degrade
 *  to a family default. ponytail: no host copy of the Go key table -- the
 *  shim's `profileFor` is the final validator and falls back to its default. */
inline std::string_view tlsclient_profile(std::string_view profile) noexcept {
    if (profile.empty()) return "chrome_120";
    // tls-client keys are snake_case; Go's profileFor is the final validator.
    if (profile.starts_with("chrome_") || profile.starts_with("firefox_") ||
        profile.starts_with("safari_") || profile.starts_with("ios_") ||
        profile.starts_with("ipad_") || profile.starts_with("android_") ||
        profile.starts_with("mac_")) {
        return profile;
    }
    // ff* is a curl-impersonate alias, not a MappedTLSClients key.
    if (family_of(profile) == Family::Firefox) return "firefox_117";
    return "chrome_120";
}

/** \brief Serve one request through the dlopen'd tls-client shared library.
 *  Single JSON-text contract; `plain` skips profile impersonation. */
Result tlsclient_fetch(const Request& req, std::string_view profile, const std::string& proxy);

/** \brief Path of the dlopen'd Go c-shared `libtlsc.so` (empty = unset).
 *  Called once at startup from config; no silent fallback when unset. */
void configure_tlsclient(const std::string& lib_path);

} // namespace fetch
