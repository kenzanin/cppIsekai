#pragma once

/** \file fetch_wreq.hpp
 *  \brief The one HTTP engine: wreq (Rust, BoringSSL) reached over its C ABI.
 *  Change fetch-single-engine-wreq replaces the curl-impersonate pair and the
 *  tls-client Go shim with this single dlopened library. */

#include <string>
#include <string_view>

#include "fetch/fetch.hpp"

namespace fetch {

/** \brief Path of libwreq_ffi.so; called once at boot from the config. */
void configure_wreq(const std::string& lib_path);

/** \brief Map a manifest/host profile onto a wreq key (D4). Exact
 *  `family_rest` keys pass through; legacy curl-style names come from one
 *  table; empty resolves to the engine default. */
std::string wreq_profile(std::string_view profile);

/** \brief Run one request through wreq; \p profile is a raw caller value
 *  (mapped here). */
Result wreq_fetch(const Request& req, std::string_view profile, const std::string& proxy);

} // namespace fetch
