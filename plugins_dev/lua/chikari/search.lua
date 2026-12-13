-- chikari search: GET /api/series?sort=popular&q=<q>&type=manga&... The list
-- endpoint doubles as search; title-only keyword search, page maps onto offset.
local c = require("common")

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local limit = tonumber(params.limit) or 36
  local offset = (page - 1) * limit

  local url = c.API
    .. "/series?sort=popular"   -- no type filter (medium comic|manga|novel); adult=true FILTERS to nsfw-only, omit it
    .. "&limit=" .. limit
    .. "&offset=" .. offset
  if q ~= "" then
    url = url .. "&q=" .. host.url_encode(q)
  end

  local data, err = c.get_json(url)
  if not data then
    return { ok = false, error = "search: " .. err }
  end
  local items = {}
  for _, s in ipairs(data.items or {}) do
    items[#items + 1] = {
      id = tostring(s.slug or s.id),
      name = tostring(s.title or ""),
      cover = tostring(s.cover_url or ""),
      status = tostring(s.status or "unknown"),
      tags = {},
      release_at = 0,
      chapters = tonumber(s.chapter_count) or 0,
    }
  end
  return { ok = true, data = { items = items, total = tonumber(data.total) or #items } }
end
