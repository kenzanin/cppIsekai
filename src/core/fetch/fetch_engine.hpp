#pragma once

/** \file fetch_engine.hpp
 *  \brief The HTTP engines behind one C ABI: isekai-req (libisekai_req.so),
 *  dlopened at boot. `[fetch] engine` picks wreq (browser emulation), plain
 *  system libcurl, or rci (curl-impersonate on BoringSSL, dlopened by the
 *  library itself); anything else falls back to wreq. Cookies stay host-owned (D3). */

#include <string>
#include <string_view>

#include "core/fetch/fetch.hpp"

namespace fetch {

/** \brief Boot wiring: library path + engine id ("wreq" | "curl" | "rci").
 *  An empty or unknown engine keeps wreq; an empty path fails every request loudly. */
void configure_engine(std::string lib_path, std::string engine);

/** \brief Engine id in use ("wreq" by default). */
std::string_view engine_id();

/** \brief Canonical profile key for \p want on \p engine (the library owns the
 *  spelling), else that engine's newest profile. Empty engine = the configured
 *  one; empty result on the plain-curl engine, which has no emulation. */
std::string resolve_profile(std::string_view want, std::string_view engine = {});

/** \brief Run one request; \p profile is a raw caller value (resolved here). */
Result engine_fetch(const Request& req, std::string_view profile, const std::string& proxy);

} // namespace fetch
