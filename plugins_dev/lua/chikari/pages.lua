-- chikari pages: chapter id "<slug>/<chapter>" splits into
-- GET /api/series/<slug>/chapters/<chapter> -> {pages = [url,...]}, already in
-- dense reading order.
local c = require("common")

return function(params)
  local id = params.id or ""
  local m = host.re2.find("^([^/]+)/([^/]+)$", id)
  if #m < 3 then
    return { ok = false, error = "pages: unrecognised chapter id " .. id }
  end
  local slug, ch = m[2], m[3]
  local data, err = c.get_json(c.API .. "/series/" .. slug .. "/chapters/" .. ch)
  if not data then
    return { ok = false, error = "pages: " .. err }
  end
  local pages = data.pages or {}
  if #pages == 0 then
    return { ok = false, error = "pages: empty chapter" }
  end
  local out = {}
  for _, u in ipairs(pages) do
    out[#out + 1] = tostring(u)
  end
  return { ok = true, data = out }
end
