#pragma once

/** \file content.hpp
 *  \brief Chapter-id resolution and image-url helpers shared by the content
 *  TUs. Transport-independent -- filesystem and string work only. */

#include <string>

namespace core::content {

/** \brief Cache-full check for one chapter: the chNNN dir under
 *  <root>/img/<ns>/manga/<slug>/ holds >= \p pages page files. `ns` is the
 *  cache namespace (Cache::ns()), not the raw plugin id. */
bool chapter_cached(const std::string& namespace_name, const std::string& slug, int chapter, int pages,
                     const std::string& chapter_id = {});

/** \brief Percent-decode a query value (crow's param() does this internally;
 *  the raw_url path must match or curl receives a literal "%3A%2F" host). */
std::string pct_decode(const std::string& value);

} // namespace core::content
