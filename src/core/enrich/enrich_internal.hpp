#pragma once

/** \file enrich_internal.hpp
 *  \brief The http-facing names of the enrichment core, kept in http::api so
 *  the route TUs and the tests do not churn after the core split. */

#include "core/api.hpp"
#include "core/enrich_core/enrich.hpp"
#include "core/enrich_core/enrich_source.hpp"
#include "enrich_legacy.hpp"
#include "transport/http/api_ctx.hpp"

namespace http::api {

using core::ApiOut;

} // namespace http::api
