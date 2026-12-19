#pragma once

/** \file api.hpp
 *  \brief Transport-free API reply: status code + body. Core handlers return
 *  this; the crow layer maps it to a response once (http/api_ctx.hpp). */

#include <string>

namespace core {

struct ApiOut {
    int status = 200;
    std::string body;
};

} // namespace core
