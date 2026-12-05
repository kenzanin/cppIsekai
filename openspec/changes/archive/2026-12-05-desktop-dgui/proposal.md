Desktop GUI (`cppIsekai-dgui`) renders the full cppIsekai experience in a native
GLFW + OpenGL3 + Dear ImGui window, talking to the daemon over its existing HTTP
API only. It lives in `src/dgui/` and is an opt-in xmake target so `xmake -y`
stays headless.

## Scope

Library, Search, Manga Detail (metadata, chapters, read/skip flags, CBZ export,
remove), OpenGL3 manga reader (zoom, pan, fit modes, chapter switch, position
sync), Plugins, Settings, Logs.

## Deferred

The enrichment wizard and the migrate flow are not in this change; they are
tracked as `desktop-dgui-admin-extras`.
