-- Verbatim blocks from plugins_dev/lua/manga-doom/main.lua, isolated from HTTP
-- so the three rules that are easy to get wrong are testable hermetically:
-- the listing ROW regex (RE2, not Lua patterns), the cover host pick (numeric
-- file names are refused by the origin, descriptive ones by the CDN), and the
-- pager bound.
local CDN = "https://9giiu0g54k8c.redirectto.cc/s16/manga/"
local SEARCH_PAGE = 12
local CAT_PAGE = 20

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

local ROW = [[(?s)<a href="https://manga-doom[.]com/([^"/]+)" title="[^"]*">\s*]] ..
            [[<img src="([^"]+)"[^>]*class="img-responsive mobile-img">]] ..
            [[.*?<dt class="manga-title">\s*<a href="[^"]*"[^>]*>([^<]+)</a>]] ..
            [[.*?<dt>Status:</dt>\s*<dd>([^<]*)</dd>]]

local function cover_url(origin_url)
  local pid, file = tostring(origin_url or ""):match("/pictures/(%d+)/([^/?#]+)$")
  if not pid then
    return tostring(origin_url or "")
  end
  if tonumber(pid) < 1200 or file:match("^%d") then
    return CDN .. pid .. "/" .. file
  end
  return tostring(origin_url)
end

local function last_page_of(body)
  local nav = host.re2.capture([[(?s)<nav class="centered-numbering-pagination">(.*?)</nav>]], body)
  if not nav then
    return 0
  end
  local max = 0
  for m in nav:gmatch('data%-page="%d+">(%d+)</a>') do
    max = math.max(max, tonumber(m) or 0)
  end
  return max
end

local function rows_of(body)
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(ROW, body)) do
    local slug, cover, title, status = m[2], m[3], clean(m[4]), clean(m[5])
    if slug and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = {
        id = slug,
        name = title,
        cover = cover_url(cover),
        status = host.text.normalize_status(status),
      }
    end
  end
  return items
end

-- The window plan for a (page, limit) host request against a site page size.
local function window_plan(page, limit, size)
  local offset = (page - 1) * limit
  local site_page = math.floor(offset / size) + 1
  return offset, site_page, offset - (site_page - 1) * size
end

function handle(req)
  local p = req.params or {}
  if req.method == "rows" then
    local items = rows_of(tostring(p.html or ""))
    return { ok = true, data = { n = #items, items = items } }
  end
  if req.method == "cover" then
    return { ok = true, data = { url = cover_url(tostring(p.url or "")) } }
  end
  if req.method == "last_page" then
    return { ok = true, data = { last = last_page_of(tostring(p.html or "")) } }
  end
  if req.method == "window_plan" then
    local size = (p.kind == "category") and CAT_PAGE or SEARCH_PAGE
    local offset, site_page, start = window_plan(tonumber(p.page) or 1, tonumber(p.limit) or SEARCH_PAGE, size)
    return { ok = true, data = { offset = offset, site_page = site_page, start = start } }
  end
  return { ok = false, error = "unknown method" }
end
