## Decisions

- **D1 — Strict Module Isolation**: All desktop UI code lives in `src/dgui/` and builds as a separate `xmake` target (`cppIsekai-dgui`). Existing daemon logic is not mixed with GUI state.
- **D2 — Toolkit & Loop**: Dear ImGui + GLFW + OpenGL3 with `glfwWaitEvents()` so idle CPU usage stays near zero.
- **D3 — Daemon Transport**: `src/dgui/` acts as an HTTP/WS client against the running `cppIsekai` daemon, reusing existing `/api/*` endpoints (`/api/library`, `/api/detail`, `/api/chapters`, `/api/pages`, `/api/position`, `/api/plugins`, `/config`, `/api/logs`, `/cache/img`, etc.) and adding new JSON/WS endpoints in `src/http/` only where HTML-only routes lack JSON parity.
- **D4 — OpenGL3 Manga Reader**: Pages are decoded (PNG/JPEG/WebP) off-thread and uploaded to OpenGL3 textures for smooth zooming, panning, fit-width/fit-height/original modes, and page/scroll navigation.

## View Parity Map

1. **Library**: Cover grid, search/filter (`done:hide`, etc.), pin/remove, dim/blur toggles (`/api/library`, `/api/display/*`).
2. **Search**: Plugin selector, query input, result grid, save to library (`/plugin/<site>/search`, `POST /api/library`).
3. **Manga Detail**: Metadata, cover, enrichment/recommendations, chapter list with read/skip flags, refresh, CBZ export, and migrate (`/api/detail/*`, `/api/chapters/*`, `/chapter/*`, `/api/enrichment/*`, `/api/migrate`, `/export/cbz`).
4. **Manga Reader (OpenGL3)**: Page texture viewer, chapter switch, position sync (`/api/pages/*`, `/api/position/*`, `/reader/position`, `/cache/img`).
5. **Plugins / Settings / Logs / About**: Plugin enable/reload/cache-clear, config editor, live log viewer, health/about (`/api/plugins`, `/config`, `/api/logs`, `/health`).