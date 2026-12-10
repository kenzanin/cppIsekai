-- Verbatim blocks from plugins_dev/lua/mangataro/main.lua, isolated from HTTP
-- so the two rules that are easy to get wrong are testable hermetically: the
-- /browse genre-chip regex (find_all yields the whole match as m[1], so the
-- captures start at m[2]) and the host-window -> 24-row site-page mapping.
local SITE_PAGE = 24

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

local function slug_of(url)
  return tostring(url or ""):match("/manga/([^/?#]+)")
end

local function parse_genre_chips(body)
  local ids, names = {}, {}
  for _, m in ipairs(host.re2.find_all(
    [[data-value="(\d+)"><div class="flex items-center gap-2">\s*<span[^>]*></span>\s*([^<]+)</div>]], body)) do
    local id, label = m[2], clean(m[3]) -- find_all: m[1] is the whole match
    if label ~= "" and tonumber(id) < 2000 then
      ids[label:lower()] = id
      names[#names + 1] = label
    end
  end
  return ids, names
end

local function window_plan(page, limit)
  local offset = (page - 1) * limit
  local site_page = math.floor(offset / SITE_PAGE) + 1
  return offset, site_page, offset - (site_page - 1) * SITE_PAGE
end

function handle(req)
  local p = req.params or {}
  if req.method == "slug_of" then
    return { ok = true, data = { slug = slug_of(p.url) } }
  end
  if req.method == "genre_ids" then
    local ids, names = parse_genre_chips(tostring(p.html or ""))
    local out = {}
    for name in tostring(p.tags or ""):gmatch("[^,]+") do
      local id = ids[trim(name):lower()]
      if id then
        out[#out + 1] = id
      end
    end
    return { ok = true, data = { ids = out, names = names } }
  end
  if req.method == "window_plan" then
    local offset, site_page, start = window_plan(tonumber(p.page) or 1, tonumber(p.limit) or SITE_PAGE)
    return { ok = true, data = { offset = offset, site_page = site_page, start = start } }
  end
  return { ok = false, error = "unknown method" }
end
