# Tasks

- [ ] 1.1 Add Dear ImGui, GLFW, and image decoding dependencies + `cppIsekai-dgui` target in `xmake.lua`
- [ ] 1.2 Scaffold `src/dgui/` (GLFW + OpenGL3 + Dear ImGui context, navigation shell, event-driven loop)
- [ ] 1.3 Implement daemon HTTP client and async image-to-GL-texture cache/loader in `src/dgui/`
- [ ] 1.4 Audit `src/http/` and add any missing JSON/WS endpoints needed for full Web UI parity
- [ ] 1.5 Implement Library and Search views in `src/dgui/`
- [ ] 1.6 Implement Manga Detail view (metadata, chapter list, read/skip flags, enrichment, CBZ export, migrate) in `src/dgui/`
- [ ] 1.7 Implement OpenGL3 Manga Reader view (zoom, pan, fit modes, chapter switch, position sync) in `src/dgui/`
- [ ] 1.8 Implement Plugins, Settings, and Logs/About views in `src/dgui/`
- [ ] 1.9 Verify clean build (`xmake -y`) and tests (`xmake test`) with zero warnings
