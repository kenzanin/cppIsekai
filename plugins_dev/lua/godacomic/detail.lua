-- GodaComic detail: /manga/<slug> carries the title (status chip nested in the
-- h1), cover, author, genre chips and the synopsis paragraph. The chapter list
-- is not here -- it lives on /chapterlist/<slug> -- so the page's data-mid is
-- the only thing chapters() needs from this fetch.
local c = require("common")

return function(params)
  local slug = params.id or ""
  if slug == "" then
    return { ok = false, error = "detail: no id" }
  end
  local url = c.series_url(slug)
  local body, err = c.get(url)
  if not body then
    return { ok = false, error = "detail: " .. err }
  end
  local f = c.detail_fields(body)
  if f.mid ~= "" then
    host.storage.set("mid:" .. slug, f.mid)
  end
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
