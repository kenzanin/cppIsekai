#pragma once

#include "app_state.hpp"

#include <string>
#include <vector>

namespace dgui {

/**
 * \brief Build the POST /api/migrate request body with escaped strings via glaze.
 */
[[nodiscard]] inline std::string migrate_request_body(const std::string& from_plugin, const std::string& from_slug,
                                                      const std::string& to_plugin, const std::string& to_slug) {
    glz::generic root;
    auto& obj = root.data.emplace<glz::generic::object_t>();
    obj["from_plugin"].data = from_plugin;
    obj["from_slug"].data = from_slug;
    obj["to_plugin"].data = to_plugin;
    obj["to_slug"].data = to_slug;
    return glz::write_json(root).value_or(std::string{});
}

} // namespace dgui
