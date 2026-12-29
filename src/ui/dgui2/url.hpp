#pragma once

// Pure URL handling of the webview shell: no webview, no display, so it is
// testable without a window.

#include <string>
#include <string_view>

namespace dgui2 {

/// \brief Normalized daemon base URL: http:// scheme, no trailing slash.
/// The webview backend aborts on a scheme-less URL, so argv[1] may omit it.
[[nodiscard]] inline std::string daemon_url(std::string_view arg) {
    std::string url(arg.empty() ? "127.0.0.1:8090" : std::string(arg));
    if (url.find("://") == std::string::npos) {
        url = "http://" + url;
    }
    const auto host = url.find("://") + 3;
    while (url.size() > host && url.back() == '/') {
        url.pop_back();
    }
    return url;
}

} // namespace dgui2
