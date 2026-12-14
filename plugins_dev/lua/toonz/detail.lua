-- Toonz detail: /api/suggestions?comicId=<id> carries status/genres/description
-- but no cover or slug; cover is the standard /uploads/covers/<slug>.webp path.
local c = require("common")

return function(params)
  local id = c.id_str(params.id)
  if id == "" then
    return { ok = false, error = "detail: no id" }
  end
  local doc, err = c.get_json("/api/suggestions?comicId=" .. c.url_encode(id))
  if not doc then
    return { ok = false, error = "detail: " .. err }
  end
  local slug = c.slug_of(id, doc.title)
  return { ok = true, data = {
    id = id,
    name = doc.title or "",
    cover = c.cover_of("covers/" .. slug .. ".webp"),
    status = host.text.normalize_status(doc.status or ""),
    tags = c.genre_names(doc),
    description = host.text.clean(tostring(doc.description or "")),
    authors = {},
    artists = {},
    release_at = tonumber(doc.releaseYear) or 0,
    url = c.SITE .. "/manga/" .. slug,
    chapters = tonumber(#(doc.chapters or {})) or 0,
  } }
end
