#pragma once

#include <string>
#include <string_view>

#include "fetch/fetch.hpp" // Family, family_of

namespace fetch {

/** \brief Curl profile string -> tls-client `MappedTLSClients` key
 *  (bogdanfinn/tls-client v1.18.1). Foreign-family profiles degrade to the
 *  linked family's default key; empty profile picks the engine default.
 *  Keys are tls-client v1.18.1 `MappedTLSClients` keys (snake_case).
 *  ponytail: family-level mapping; add per-version rounding when a caller
 *  needs exact fingerprint pinning. */
inline std::string_view tlsclient_profile(std::string_view profile) noexcept {
    if (family_of(profile) == Family::Firefox) {
        return "firefox_117";
    }
    // tls-client keys are snake_case; curl-style names still round to chrome_120.
    if (profile.starts_with("chrome_")) return profile;
    return "chrome_120";
}

/** \brief Serve one request through the dlopen'd tls-client shared library.
 *  Single JSON-text contract; `plain` skips profile impersonation. */
Result tlsclient_fetch(const Request& req, std::string_view profile, const std::string& proxy);

/** \brief Path of the dlopen'd Go c-shared `libtlsc.so` (empty = unset).
 *  Called once at startup from config; no silent fallback when unset. */
void configure_tlsclient(const std::string& lib_path);

} // namespace fetch
