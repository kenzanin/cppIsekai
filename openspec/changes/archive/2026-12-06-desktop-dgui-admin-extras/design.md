## D1: Enrichment reads the existing JSON routes

`/api/enrichment`, `/api/enrichment/<plugin>/detail`,
`/api/enrichment/<plugin>/recommendations`, `/api/enrichment/<plugin>/covers`,
`/api/enrichment/chosen` and `/api/enrichment/reset` already exist; the view is
a thin client with a candidate list, mirroring the web wizard's steps.

## D2: Migrate is a form, not a route

`POST /api/migrate` takes the source pair plus the chosen target; the view needs
the plugin list (`/api/plugins`) for the target picker and must refresh the
library grid afterwards (`state.library_dirty`).