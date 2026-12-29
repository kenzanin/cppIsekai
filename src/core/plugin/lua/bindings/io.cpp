#include "core/plugin/lua/bindings.hpp"

#include <iostream>

namespace plugin::lua {

void bind_io(lua_State* L) {
    sol::state_view sv(L);

    // io.lines(path) was removed: it opened any host path (see fs.hpp for the
    // confined read). Only stdin line reads remain.
    sol::table io = sv.create_named_table("io");
    io["read"] = [] -> std::optional<std::string> {
        std::string line;
        if (std::getline(std::cin, line)) {
            return line;
        }
        return std::nullopt;
    };
}

} // namespace plugin::lua
