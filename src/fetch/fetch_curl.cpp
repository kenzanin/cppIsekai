/** \file fetch_curl.cpp
 *  \brief The one libcurl table this binary links, per `fetch_engine`. */
#include "fetch_internal.hpp"

#include <curl/curl.h>

// curl-impersonate exports curl_easy_impersonate but this host's curl headers
// predate the symbol; see knowledge/references/dependency-api.md.
extern "C" CURLcode curl_easy_impersonate(CURL*, const char*, unsigned);

namespace fetch {
namespace {
#if defined(CPPISEKAI_FETCH_ENGINE_SYSTEM) || defined(CPPISEKAI_FETCH_ENGINE_TLSCLIENT)
// D2: plain system libcurl has no impersonate entry point.
constexpr CurlApi::ImpersonateFn kImpersonate = nullptr;
#else
constexpr CurlApi::ImpersonateFn kImpersonate = &curl_easy_impersonate;
#endif

constexpr CurlApi kLinked = {
    &curl_easy_init,    &curl_easy_cleanup, &curl_easy_setopt, &curl_easy_perform,
    &curl_easy_getinfo, &curl_slist_append, &curl_easy_strerror, kImpersonate,
};
} // namespace

const CurlApi& linked_api() { return kLinked; }
} // namespace fetch
