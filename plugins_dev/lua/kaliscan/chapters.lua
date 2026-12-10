local c = require("common")
local BASE = c.BASE
local genres = c.genres
local util = c.util
local MAX_RESULT_PAGES = c.MAX_RESULT_PAGES
local http_req = c.http_req
return function(params)
  local id = tostring(params.id or "")
  local body, err = http_req(BASE .. "/manga/" .. id)
  if err ~= nil then
    return { ok = false, error = err }
  end
  local out = util.parse_chapter_list(body, id)
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end
