#include "core/fetch/fetch.hpp"
#include "core/fetch/fetch_engine.hpp"
#include "core/fetch/fetch_render.hpp"

namespace fetch {

Result sync(const Request& req, const std::string& proxy_in) {
    // D6 loopback exemption: the local browser daemon is reached direct even
    // when a host-wide proxy is configured; external hosts unchanged.
    const std::string proxy = (!proxy_in.empty() && is_loopback_url(req.url)) ? std::string {} : proxy_in;
    const bool renderer = req.profile == "lightpanda" || req.profile == "obscura";
    if (renderer && (req.method.empty() || req.method == "GET")) {
        return rendered_fetch(req);
    }
    // Engines live behind fetch_engine.hpp: renderers on a non-GET degrade to
    // the engine default, everything else rides the configured engine.
    return engine_fetch(req, renderer ? std::string_view {} : req.profile, proxy);
}

} // namespace fetch
