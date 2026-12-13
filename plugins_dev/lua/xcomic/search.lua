-- xcomic search: GET /search?word=<q> HTML result cards (48/page, paginate
-- with &page=N). The site reads `word`, not `q` -- `q` is ignored and the
-- page falls back to the default 48-title listing. Card:
-- <a href="/title/<tid>" ...><img alt="<name>" src="<cover>">
local c = require("common")

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  if q == "" then
    return { ok = false, error = "search: query required" }
  end
  local h, err = c.body(c.SITE .. "/search?word=" .. host.url_encode(q) .. "&page=" .. page)
  if not h then
    return { ok = false, error = "search: " .. err }
  end
  local items = {}
  for tid, name, cover in h:gmatch('<a href="/title/([a-z0-9]+)"[^>]*><img alt="([^"]+)" src="([^"]+)"') do
    -- covers are either site-relative /_f/... or absolute CDN URLs
    if not cover:match("^https?://") then
      cover = c.SITE .. cover
    end
    items[#items + 1] = {
      id = tid,
      name = c.unescape(name),
      cover = cover,
      status = "unknown",
      tags = {},
      release_at = 0,
      chapters = 0,
    }
  end
  return { ok = true, data = { items = items, total = #items } }
end
