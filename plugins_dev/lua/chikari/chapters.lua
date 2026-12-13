-- chikari chapters: one GET /api/series/<slug>/chapters?order=asc&full=true
-- returns the whole list as {number, title, created_at}. Chapter id mirrors the
-- site route: the chapter number string.
local c = require("common")

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = true, data = {} }
  end
  local data, err = c.get_json(c.API .. "/series/" .. id .. "/chapters?order=asc&limit=5000&offset=0&full=true")
  if not data then
    return { ok = false, error = "chapters: " .. err }
  end
  local out = {}
  for _, ch in ipairs(data.items or {}) do
    local n = tonumber(ch.number)
    if n then
      out[#out + 1] = {
        id = c.ch_str(n),
        number = n,
        title = ch.title ~= "" and tostring(ch.title) or ("Chapter " .. c.fmt_num(n)),
        release_at = 0, -- created_at is ISO with offset; host contract wants epoch
        pages = 0,
      }
    end
  end
  table.sort(out, function(a, b)
    return a.number < b.number
  end)
  return { ok = true, data = out }
end
