#include "fetch/fetch.hpp"
#include "fetch/fetch_render.hpp"
#include "fetch/fetch_wreq.hpp"

namespace fetch {

Result sync(const Request& req, const std::string& proxy_in) {
    // D6 loopback exemption: the local browser daemon is reached direct even
    // when a host-wide proxy is configured; external hosts unchanged.
    const std::string proxy = (!proxy_in.empty() && is_loopback_url(req.url)) ? std::string {} : proxy_in;
    const bool renderer = req.profile == "lightpanda" || req.profile == "obscura";
    if (renderer && (req.method.empty() || req.method == "GET")) {
        return rendered_fetch(req);
    }
    // One engine (change fetch-single-engine-wreq): renderers on a non-GET
    // degrade to the engine default, everything else rides wreq.
    return wreq_fetch(req, renderer ? std::string_view {} : req.profile, proxy);
}

} // namespace fetch
