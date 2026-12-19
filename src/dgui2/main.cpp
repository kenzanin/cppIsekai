// cppIsekai desktop shell (dgui2): the daemon's htmx UI in a native webview.
// WebKitGTK on Linux, WebView2 on Windows -- the same code, no widgets of our
// own. The UI (layout, filters, paging, covers, pinned page) is the daemon's.
//
// Opt-in target: xmake build cppIsekai-dgui2   (or ./run script with the binary)
// Usage: cppIsekai-dgui2 [daemon-base-url]   (default http://127.0.0.1:8090)
#include "icon.hpp"
#include "url.hpp"

#include <webview/webview.h>

#include <cstdio>
#include <exception>

int main(int argc, char** argv) {
    try {
        webview::webview w(false, nullptr);
        w.set_title("cppIsekai Desktop");
        w.set_size(1280, 800, WEBVIEW_HINT_NONE);
        dgui2::set_window_icon(w, "assets/tray.png"); // same icon as the daemon tray
        // The tray passes its own listen port, so argv[1] wins over the default.
        w.navigate(dgui2::daemon_url(argc > 1 ? argv[1] : "") + "/");
        w.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "cppIsekai-dgui2: %s\n", e.what());
        return 1;
    }
    return 0;
}
