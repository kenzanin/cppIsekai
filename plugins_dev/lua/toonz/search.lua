-- Toonz search: /api/search?q= -> title matches (the API ignores ?page= and
-- returns at most six rows, so the plugin does not claim pagination).
local c = require("common")

return function(params)
  local q = params.title or params.query or params.q or ""
  if q == "" then
    return { ok = false, error = "search: query required" }
  end
  local doc, err = c.get_json("/api/search?q=" .. c.url_encode(q))
  if not doc then
    return { ok = false, error = "search: " .. err }
  end
  local items = {}
  for _, r in ipairs(doc.results or {}) do
    if r.id ~= nil then
      items[#items + 1] = {
        id = c.id_str(r.id),
        name = r.title or "",
        cover = c.cover_of(r.cover_thumb or r.cover),
        status = "unknown",
        tags = {},
        authors = r.authors or {},
        chapters = 0,
        url = c.SITE .. "/manga/" .. tostring(r.slug or ""),
      }
    end
  end
  return { ok = true, data = {
    items = items,
    total = tonumber(doc.total) or #items,
    pages = 1,
  } }
end
