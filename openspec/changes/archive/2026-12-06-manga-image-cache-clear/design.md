## D1 Route
`POST /api/cache/clear-images` with `{plugin,slug}` calls `Cache::purge_pair(plugin,slug,{})`; empty body calls `Cache::purge_all_images()`. Both return `{ok:true,removed:N}`.

## D2 Scope
Only `img/<ns>/manga/<slug_dir>` is purged per title. Cover SHA files need `cover_urls` and are deliberately not purged (ponytail: pass them when cover staleness is a real case).

## D3 UI
Web detail gets a per-title icon action; Settings gets both clear-all actions; DGUI detail gets a `Clear img cache` button and reloads detail after success. `POST /plugins/cache-clear` stays API-envelope-only.
