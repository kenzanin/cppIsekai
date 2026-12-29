#pragma once

/** \file assets_loader.hpp
 *  \brief Crow mustache loader over the in-memory asset map. Transport-side
 *  adapter: assets (core) owns the map, http owns crow. */

#include "core/assets/assets.hpp"

#include <crow/mustache.h>

#include <functional>
#include <string>

namespace assets {

/** \brief Install the crow mustache loader over the asset map, chaining the
 *  previous loader for keys the map does not carry (partials share it). Call
 *  once at serve() after assets::init. Idempotent per process. */
inline void install_mustache_loader() {
    static std::function<std::string(std::string)> prev;
    static bool installed = false;
    if (installed) {
        return;
    }
    prev = crow::mustache::detail::get_loader_ref();
    crow::mustache::detail::get_loader_ref() = [](const std::string& name) -> std::string {
        if (const auto* bytes = assets::read("templates/" + name)) {
            return *bytes;
        }
        return prev ? prev(name) : std::string{};
    };
    installed = true;
}

} // namespace assets
