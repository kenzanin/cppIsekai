# tray: launch the desktop UI from the menu

## Why
The daemon's tray can open the web reader but not the desktop UI, so the GUI has to be
started by hand from a terminal and the user has to type the daemon URL when the port is
not the default.

## What Changes
- Two registry knobs under `[tray]`: `dgui_path` (desktop-UI binary, default the in-repo
  release build) and `dgui_label` (menu entry text).
- The tray adds an "Open Desktop UI" entry when `dgui_path` resolves to an existing file;
  empty or missing path means no entry (the rest of the menu is unchanged).
- The launched binary receives the daemon base URL as argv[1] (`cppIsekai-dgui` already
  hardcoded 8090, so a custom `[server] port` needs this).
