#include "http_client.hpp"

namespace plugin {

FetchResult fetch_sync(const std::string& url, long timeout_ms, const std::string& profile, const std::string& method,
                       const std::string& body, const std::string& accept_header, const std::string& ua_header,
                       const std::vector<std::pair<std::string, std::string>>& extra_headers, const std::string& proxy,
                       const std::string& cookie_jar, bool plain, bool no_retry, const FetchDefaults* defaults) {
    fetch::Request req;
    const std::string effective_proxy = defaults != nullptr && !defaults->proxy.empty() ? defaults->proxy : proxy;
    req.url = url;
    req.timeout_ms = defaults != nullptr && defaults->timeout_ms > 0 ? static_cast<long>(defaults->timeout_ms) : timeout_ms;
    req.profile = profile;
    req.method = method;
    req.body = body;
    req.accept_header = accept_header;
    req.ua_header = ua_header;
    req.headers = extra_headers;
    req.cookie_jar = cookie_jar;
    req.plain = plain;
    req.no_retry = no_retry;
    if (defaults != nullptr) {
        req.engine = defaults->engine;
        if (req.ua_header.empty()) { req.ua_header = defaults->user_agent; }
        req.tls_profile = defaults->tls_profile;
        req.follow_redirects = defaults->follow_redirects;
        req.max_body = defaults->max_body;
    }
    return fetch::sync(req, effective_proxy);
}

} // namespace plugin
