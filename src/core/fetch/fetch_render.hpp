#pragma once

/** \file fetch_render.hpp
 *  \brief Headless-renderer fetch: `profile` = lightpanda | obscura (GET only).
 *  Unrelated to the transport engine; see change fetch-single-engine-wreq D6. */

#include "core/fetch/fetch.hpp"

namespace fetch {

/** \brief Render \p req through the external browser tool and return its HTML. */
Result rendered_fetch(const Request& req);

} // namespace fetch
