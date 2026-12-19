## Decisions

- **D1 -- Backend: one vendored webview header instead of a widget toolkit.** It selects WebKitGTK (Linux) or WebView2 (Windows) at compile time, so the shell owns no widgets and the UI stays the daemon's htmx pages.
- **D2 -- Vendor, not xrepo.** xmake-repo has no `webview` package (only `qt5webview`), so `third_party/webview` holds the pinned header + LICENSE like traypp/wasm3.
- **D3 -- Keep one pure helper with a test.** `daemon_url` normalizes `argv[1]`: empty -> local daemon, missing scheme -> `http://`, trailing slashes trimmed, because the webview backend aborts on a scheme-less URL. Everything else in the shell is a call into webview.
- **D4 -- Delete the FLTK shell instead of keeping both.** The web UI already implements layout, filters, paging, covers and the pinned page; a second native implementation would drift.

## Verification

- `xmake build cppIsekai-dgui2` is zero-warning and produces the binary; `xmake -y` stays headless.
- `xmake test test_dgui2` is green.
- Smoke run against the live daemon under Xvfb; the screenshot shows the library UI.