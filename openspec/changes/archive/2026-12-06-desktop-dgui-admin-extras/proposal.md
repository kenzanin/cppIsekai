The desktop GUI ships library, search, detail, reader, plugins, settings and logs.
Two Web UI flows have no ImGui counterpart yet: the enrichment wizard (candidate
covers/recommendations with per-source picking) and the migrate flow
(`GET /view/migrate/<plugin>/<slug>`, mutate with `POST /api/migrate`).

This change closes that gap so the desktop GUI reaches full admin parity.