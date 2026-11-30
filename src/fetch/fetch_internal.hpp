/** \file fetch_internal.hpp
 *  \brief Internal seam: the single curl-family function table this binary links.
 *
 *  Exactly one engine links per process (design D1): `xmake` `option.fetch_engine`
 *  picks chrome (default), firefox or system at configure time and defines
 *  CPPISEKAI_FETCH_ENGINE_{CHROME,FIREFOX,SYSTEM}. */
#pragma once
#include "fetch.hpp"
#include "curl/curl.h"

#include <string>
#include <string_view>
namespace fetch {
struct CurlApi {
    using ImpersonateFn = CURLcode (*)(CURL*, const char*, unsigned);

    CURL* (*easy_init)();
    void (*easy_cleanup)(CURL*);
    CURLcode (*easy_setopt)(CURL*, CURLoption, ...);
    CURLcode (*easy_perform)(CURL*);
    CURLcode (*easy_getinfo)(CURL*, CURLINFO, ...);
    curl_slist* (*slist_append)(curl_slist*, const char*);
    const char* (*easy_strerror)(CURLcode);
    /** Null on the system build: plain TLS, no impersonation. */
    ImpersonateFn easy_impersonate;
};

/** \brief This binary's engine table. */
const CurlApi& linked_api();

/** \brief Which engine family this binary was built with. */
enum class LinkFamily { Chrome, Firefox, System };

inline LinkFamily linked_family() {
#if defined(CPPISEKAI_FETCH_ENGINE_SYSTEM)
    return LinkFamily::System;
#elif defined(CPPISEKAI_FETCH_ENGINE_FIREFOX)
    return LinkFamily::Firefox;
#else
    return LinkFamily::Chrome;
#endif
}

/** \brief The profile the linked engine can honour (D3): empty on the system
 *  build, the engine's default when the request names the other family. */
inline std::string_view effective_profile(std::string_view profile) {
    switch (linked_family()) {
    case LinkFamily::System:
        return {};
    case LinkFamily::Firefox:
        return profile.empty() || family_of(profile) != Family::Firefox ? "ff153" : profile;
    case LinkFamily::Chrome:
        break;
    }
    return profile.empty() || family_of(profile) != Family::Chrome ? "chrome116" : profile;
}

/** Headless-renderer fetch for CF-challenge sites; defined in fetch_render.cpp. */
Result rendered_fetch(const Request& req);
} // namespace fetch
