-- Linkmanga detail: /manga/<slug>/ carries the title, summary_image cover,
-- author/genre/status rows and the synopsis; the chapter list is on the same
-- page, so chapters() reuses this fetch through storage.
local c = require("common")

return function(params)
  local slug = params.id or ""
  if slug == "" then
    return { ok = false, error = "detail: no id" }
  end
  local url = c.series_url(slug)
  local body = c.fetch_html(url)
  if not body then
    return { ok = false, error = "detail: fetch failed for " .. url }
  end
  local f = c.detail_fields(body)
  return { ok = true, data = {
    id = slug,
    name = f.name,
    cover = f.cover,
    status = f.status,
    tags = f.tags,
    authors = f.author ~= "" and { f.author } or {},
    artists = {},
    description = f.description,
    release_at = 0,
    url = url,
  } }
end
