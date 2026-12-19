## Why

The FLTK experiment (`src/dgui2`) re-implements the library screen in C++ while the daemon already serves the same htmx UI. The measured webview PoC (WebKitGTK on Linux) rendered that UI natively from ~25 lines of shell code, and on Windows WebView2 is part of Windows 10/11, so the shell needs no bundled runtime.

## What Changes

- Vendor the `webview` single header (MIT, 0.12.0) under `third_party/webview`.
- Replace the FLTK shell in `src/dgui2` with a webview shell: normalize the daemon base URL from `argv[1]` and open it in a native window.
- Retarget `cppIsekai-dgui2` from `fltk` to `webkit2gtk-4.1` + `gtk+-3.0`, keep it opt-in, and keep the zero-warning gate by including the vendored header as a system include.
- Drop the FLTK-only C++ library model, cover loader, widgets and their tests; keep one pure URL helper with its test.

## Out of Scope

Tray integration, shell-only shortcuts (pin page, reader keys), and packaging the shell for Windows.