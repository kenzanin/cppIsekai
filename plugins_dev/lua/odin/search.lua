local c = require("common")
local BASE = c.BASE
local GENRE_PATH = c.GENRE_PATH
local http_req = c.http_req
local find1 = c.find1
local slug_of = c.slug_of
return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local genres = params.tags or params.genres or {}
  if type(genres) == "string" then
    local list = {}
    for name in genres:gmatch("[^,]+") do
      list[#list + 1] = host.text.trim(name)
    end
    genres = list
  end

  local url
  if type(genres) == "table" and #genres > 0 then
    local slug = require("genres").map[genres[1]] or genres[1]
    url = BASE .. GENRE_PATH .. host.url_encode(slug) .. "/"
    if page > 1 then
      url = url .. "page/" .. tostring(page) .. "/"
    end
  else
    url = BASE .. "/?s=" .. host.url_encode(q) .. "&post_type=wp-manga"
    if page > 1 then
      url = url .. "&paged=" .. tostring(page)
    end
  end

  local body, err = http_req(url)
  if err ~= nil then
    return { ok = false, error = err }
  end

  -- Both card layouts (search c-tabs-item__content, genre archive
  -- page-item-detail) share one anchor shape: <a href="/manga/<slug>/" title="T"> <img src>.
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(
    [[(?s)<a href="([^"]*/manga/[^"/]+/)"[^>]*title="([^"]*)"[^>]*>\s*<img[^>]*\ssrc="([^"]+)"]], body)) do
    local slug = slug_of(m[2])
    if slug and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = {
        id = slug,
        name = host.text.unescape(host.text.trim(m[3])),
        cover = host.text.trim(m[4]),
      }
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end
