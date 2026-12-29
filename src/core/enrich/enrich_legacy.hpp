#pragma once

/** \file enrich_legacy.hpp
 *  \brief The http-facing names of the enrichment core, kept in http::api so
 *  the route TUs and the tests do not churn after the core split. */

#include "core/enrich_core/enrich.hpp"

namespace http::api {

using core::enrich::apply_chosen;
using core::enrich::chosen_cover;
using core::enrich::chosen_field;
using core::enrich::chosen_title;
using core::enrich::materialize_detail;
using core::enrich::normalize_chosen;
using core::enrich::promote_saved_cached;
using core::enrich::saved_detail_response;
using core::enrich::stored_source;

} // namespace http::api
