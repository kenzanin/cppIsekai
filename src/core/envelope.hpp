#pragma once

/** \file envelope.hpp
 *  \brief Core ABI-envelope helpers: parse a plugin envelope, read its `data`,
 *  and key the api_cache. Transport-independent (no crow). */

#include "core/cache/sha1.hpp"

#include <glaze/glaze.hpp>

#include <cstdint>
#include <optional>
#include <string>

/** Constant TTL for the api_cache read model; ponytail: knob later. */
inline constexpr std::int64_t kApiCacheTtl = std::int64_t{24} * 3600;

/** \brief `ok` of an ABI envelope; anything but a literal true is a failure
 *  to serve. */
inline bool envelope_ok(const glz::generic& g) {
    const auto* obj = std::get_if<glz::generic::object_t>(&g.data);
    if (obj == nullptr) {
        return false;
    }
    const auto* const ok = obj->find("ok");
    const auto* b = ok == obj->end() ? nullptr : std::get_if<bool>(&ok->second.data);
    return (b != nullptr) && *b;
}

/** \brief `data` of an ok ABI envelope, copied; nullopt on any malformed
 *  shape. Consumers: the reader window composition and the prefetch worker. */
inline std::optional<glz::generic::array_t> envelope_data(const std::string& envelope) {
    glz::generic parsed;
    if (glz::read_json(parsed, envelope) || !envelope_ok(parsed) || !parsed.is_object()) {
        return std::nullopt;
    }
    auto* const data = parsed.get_object().find("data");
    if (data == parsed.get_object().end() || !data->second.is_array()) {
        return std::nullopt;
    }
    return data->second.get_array();
}

/** \brief sha1(plugin|method|sorted-query): params re-serialized with keys
 *  sorted (glz::generic_sorted), so permuted query order hashes to one entry.
 *  Unparsable params hash verbatim -- the route always sends an object anyway.
 *
 *  ponytail: no response-shape version in the key -- a plugin that reshapes
 *  its payload under an unchanged query serves old-shape stale; add a version
 *  segment here when a redesign actually ships. */
inline std::string stale_key(const std::string& plugin, const std::string& method, const std::string& params_json) {
    std::string canon = params_json;
    glz::generic_sorted params;
    if (!glz::read_json(params, params_json)) {
        if (auto s = glz::write_json(params)) {
            canon = std::move(*s);
        }
    }
    return sha1_hex(plugin + '|' + method + '|' + canon);
}
