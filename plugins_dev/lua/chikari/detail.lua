-- chikari detail: GET /api/series/<slug>.
local c = require("common")

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = false, error = "detail: no id" }
  end
  local m, err = c.get_json(c.API .. "/series/" .. id)
  if not m then
    return { ok = false, error = "detail: " .. err }
  end
  if not m.slug then
    return { ok = false, error = "detail: no series for " .. id }
  end

  local tags = {}
  for _, g in ipairs(m.genres or {}) do
    tags[#tags + 1] = tostring(g.name or g)
  end
  -- REST body carries no author field; year sits at m.year.
  return {
    ok = true,
    data = {
      id = tostring(m.slug or id),
      name = tostring(m.title or ""),
      cover = tostring(m.cover_url or ""),
      status = host.text.normalize_status(tostring(m.status or "")),
      tags = tags,
      release_at = tostring(m.year or ""),
      authors = {},
      description = host.text.clean(tostring(m.description or "")),
      url = c.SITE .. "/series/" .. id,
      chapters = tonumber(m.chapter_count) or 0,
    },
  }
end
