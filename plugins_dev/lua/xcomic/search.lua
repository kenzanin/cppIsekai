-- xcomic search: GET /search?q=<q> HTML result cards (48/page, paginate with
-- &page=N). Card: <a href="/title/<tid>" ...><img alt="<name>" src="<cover>">
local c = require("common")

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  if q == "" then
    return { ok = false, error = "search: query required" }
  end
  local h, err = c.body(c.SITE .. "/search?q=" .. host.url_encode(q) .. "&page=" .. page)
  if not h then
    return { ok = false, error = "search: " .. err }
  end
  local items = {}
  for tid, name, cover in h:gmatch('<a href="/title/([a-z0-9]+)"[^>]*><img alt="([^"]+)" src="([^"]+)"') do
    items[#items + 1] = {
      id = tid,
      name = c.unescape(name),
      cover = c.SITE .. cover,
      status = "unknown",
      tags = {},
      release_at = 0,
      chapters = 0,
    }
  end
  return { ok = true, data = { items = items, total = #items } }
end
