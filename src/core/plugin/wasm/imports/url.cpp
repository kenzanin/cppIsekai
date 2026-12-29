/** \file imports/url.cpp
 *  \brief env.url_encode / env.url_decode -- the shared query-component codec
 *  (plugin/url_codec.hpp), raw slot layout (in_off,in_len,out,cap) -> length.
 */

#include "host_imports.hpp"

#include "core/plugin/url_codec.hpp"

#include <cstdint>
#include <string>

namespace plugin::wasm::imports {

const void* host_url_encode([[maybe_unused]] IM3Runtime rt, IM3ImportContext ctx, uint64_t* sp, [[maybe_unused]] void* mem) {
    auto& self = *static_cast<Instance*>(ctx->userdata);
    uint64_t* args = sp + 1;
    const uint32_t in_off = arg_i32(args);
    const uint32_t in_len = arg_i32(args);
    const uint32_t out = arg_i32(args);
    const uint32_t cap = arg_i32(args);

    int32_t rc = kNotFound;
    if (const auto in = guest_str(self, in_off, in_len)) {
        const std::string res = plugin::url_encode(*in);
        if (guest_write(self, out, cap, res)) {
            rc = static_cast<int32_t>(res.size());
        } else {
            rc = kTruncated;
        }
    }
    *reinterpret_cast<int32_t*>(sp) = rc;
    return m3Err_none;
}

const void* host_url_decode([[maybe_unused]] IM3Runtime rt, IM3ImportContext ctx, uint64_t* sp, [[maybe_unused]] void* mem) {
    auto& self = *static_cast<Instance*>(ctx->userdata);
    uint64_t* args = sp + 1;
    const uint32_t in_off = arg_i32(args);
    const uint32_t in_len = arg_i32(args);
    const uint32_t out = arg_i32(args);
    const uint32_t cap = arg_i32(args);

    int32_t rc = kNotFound;
    if (const auto in = guest_str(self, in_off, in_len)) {
        const std::string res = plugin::url_decode(*in);
        if (guest_write(self, out, cap, res)) {
            rc = static_cast<int32_t>(res.size());
        } else {
            rc = kTruncated;
        }
    }
    *reinterpret_cast<int32_t*>(sp) = rc;
    return m3Err_none;
}

} // namespace plugin::wasm::imports
