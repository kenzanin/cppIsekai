#pragma once

// Window icon for the webview shell: the same PNG the daemon's tray uses, set
// on the native top-level window. webview owns the window, so this reaches
// through its native handle instead of creating one.
//
// Linux (WebKitGTK backend) sets the GTK icon; other backends are a no-op until
// they get a platform branch (Windows would use WM_SETICON on the HWND).

#include <webview/webview.h>

#include <string>

#if defined(__linux__)
#include <gtk/gtk.h>
#endif

namespace dgui2 {

/// \brief Set `png_path` as the window icon; a missing or undecodable file
///  leaves the window without one (never fatal).
inline void set_window_icon(webview::webview& w, const std::string& png_path) {
#if defined(__linux__)
    GError* err = nullptr;
    GdkPixbuf* pix = gdk_pixbuf_new_from_file(png_path.c_str(), &err);
    if (pix == nullptr) {
        if (err != nullptr) {
            g_error_free(err);
        }
        return;
    }
    if (auto window = w.window(); window.ok()) {
        gtk_window_set_icon(GTK_WINDOW(window.value()), pix);
    }
    g_object_unref(pix);
#else
    static_cast<void>(w);
    static_cast<void>(png_path);
#endif
}

} // namespace dgui2
