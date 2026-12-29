#include "core/browser/chrome.hpp"
#include "core/plugin/htmltext.hpp"
#include <spdlog/spdlog.h>
#include "core/plugin/host_codecs.hpp"
#include "core/plugin/host_crypto.hpp"
#include "core/plugin/host_text.hpp"
#include "core/plugin/host_xpath.hpp"
#include "core/plugin/url_codec.hpp"
#include "core/plugin/lua/bindings.hpp"



namespace plugin::lua {

void bind_rest(lua_State* L, const sol::table& host, const HostCtx& ctx) {
    bind_text_codecs(L, host, ctx);
    bind_re2(L, host, ctx);
    bind_crypto_html(L, host, ctx);
}

} // namespace plugin::lua
