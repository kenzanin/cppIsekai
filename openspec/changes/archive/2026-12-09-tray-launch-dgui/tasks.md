# Tasks

- [x] 1.1 register [tray] dgui_path + dgui_label in the config registry and wire config_resolve indices
- [x] 1.2 tray: resolve the binary and add the launch entry (execl with the base URL, skipped when missing)
- [x] 1.3 dgui: accept the daemon base URL as argv[1]
- [x] 1.4 tests: tray subcase covers the new knobs and resolve_dgui's missing/empty cases
- [x] 1.5 build headless daemon + cppIsekai-dgui and run xmake test green
