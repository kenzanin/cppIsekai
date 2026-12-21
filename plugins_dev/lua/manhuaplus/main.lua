-- Madara-family plugin wrapper. Search/detail/chapters/pages over stock WP-Manga
-- markup; theme-specific selectors live in the small overrides below.
local SITE = "https://manhuaplus.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 Chrome/131.0 Safari/537.36"
local ID = "manhuaplus"

local function trim(s) return (tostring(s or ""):gsub("^%s+", ""):gsub("%s+$", "")) end
local function abs(u)
  u = trim(u)
  if u == "" then return "" end
  if u:match("^https?://") then return u end
  if u:match("^//") then return "https:" .. u end
  return SITE .. (u:match("^/") and u or "/" .. u)
end
local function get(url)
  local body, err = host.http.fetch_body(url, { timeout_ms = 30000, user_agent = UA, headers = { Referer = SITE .. "/" } })
  if not body or #body == 0 then return nil, ID .. ": fetch failed " .. tostring(err) end
  return body
end
local function slug_of(u) return tostring(u or ""):match("/manga/([^/]+)") or "" end
local function chapter_no(u, label)
  local n = tonumber((tostring(label or ""):match("[Cc]hapter%s*([%d.]+)")) or "")
          or tonumber((tostring(u or ""):match("chapter%-([%d.]+)")) or "")
  return n or 0
end
local function strip(s) return trim((tostring(s or ""):gsub("<[^<>]+>", " "):gsub("%s+", " "))) end
local function status_of(h)
  if h:match("Ongoing") then return "Ongoing" end
  if h:match("Completed") then return "Completed" end
  return "Ongoing"
end

local function search(p)
  local q = trim(p.title or p.query or p.q or "")
  local page = math.max(1, tonumber(p.page) or 1)
  local u = SITE .. "/?s=" .. host.url_encode(q) .. (page > 1 and "&page=" .. page or "")
  local h, e = get(u)
  if not h then return { ok = false, error = e } end
  local items, seen = {}, {}
  -- WP-Manga cards: <div class="...c-tabs-item__content..."> ... <a href="/manga/slug/">
  for card in h:gmatch('<div class="[^"]*c%-tabs%-item__content[^"]*">(.-)<div class="[^"]*c%-tabs%-item__content') do
    local href = card:match('href="([^"]*/manga/[^"]+)"')
    local title = card:match('class="[^"]*h3[^"]*"[^>]*>%s*<a[^>]*>([^<]+)</a>')
                or card:match('<h3[^>]*>%s*<a[^>]*>([^<]+)</a>')
    local cover = card:match('data%-src="([^"]+)"') or card:match('src="([^"]+)"')
    local slug = slug_of(href)
    if slug ~= "" and not seen[slug] then
      seen[slug] = true
      items[#items+1] = { id = slug, name = trim(title), cover = abs(cover), url = abs(href),
                          status = "Ongoing", authors = {}, tags = {} }
    end
  end
  -- fallback: any /manga/<slug>/ link with a nearby img
  if #items == 0 then
    for href, cover in h:gmatch('href="([^"]*/manga/[^"]+/)"[^>]*>%s*<img[^>]+src="([^"]+)"') do
      local slug = slug_of(href)
      if slug ~= "" and not seen[slug] then
        seen[slug] = true
        items[#items+1] = { id = slug, name = slug:gsub("%-", " "), cover = abs(cover), url = abs(href),
                            status = "Ongoing", authors = {}, tags = {} }
      end
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end

local function detail(p)
  local slug = trim(p.id or "")
  if slug == "" then return { ok = false, error = ID .. ": missing id" } end
  local h, e = get(SITE .. "/manga/" .. slug .. "/")
  if not h then return { ok = false, error = e } end
  local name = trim(h:match('<meta property="og:title" content="([^"]+)"'))
                or trim(h:match('<h1[^>]*>([^<]+)</h1>'))
  local cover = trim(h:match('<meta property="og:image" content="([^"]+)"'))
                or trim(h:match('class="[^"]*wp%-post%-image[^"]*"[^>]*src="([^"]+)"'))
  local desc = h:match('<div class="summary%-content">(.-)</div>') or ""
  local tags, authors, artists = {}, {}, {}
  for t in h:gmatch('/manga%-tag/([^/"]+)') do
    if not tags[t] then tags[#tags+1] = t:gsub("%-", " "); tags[t] = true end
  end
  for a in h:gmatch('itemprop="author"[^>]*>%s*<a[^>]*>([^<]+)</a>') do authors[#authors+1] = trim(a) end
  return { ok = true, data = { id = slug, name = name, cover = abs(cover), description = strip(desc),
    status = status_of(h), authors = authors, artists = artists, tags = tags,
    release_at = 0, url = SITE .. "/manga/" .. slug .. "/" } }
end

local function chapters(p)
  local slug = trim(p.id or "")
  if slug == "" then return { ok = true, data = {} } end
  local h, e = get(SITE .. "/manga/" .. slug .. "/")
  if not h then return { ok = false, error = e } end
  local out, seen = {}, {}
  for href, label in h:gmatch('href="([^"]*chapter%-?[%d.]+/)"[^>]*>%s*(.-)%s*</a>') do
    if href:find("/manga/" .. slug .. "/", 1, true) then
      local num = chapter_no(href, label)
      local key = tostring(num)
      if not seen[key] then
        seen[key] = true
        out[#out+1] = { id = slug .. "~ch" .. key, number = num, title = strip(label),
                        url = abs(href), release_at = 0 }
      end
    end
  end
  table.sort(out, function(a,b) return a.number < b.number end)
  return { ok = true, data = out }
end

local function pages(p)
  local slug, id = tostring(p.id or ""):match("^(.-)~(.-)$")
  if not slug or not id then return { ok = false, error = ID .. ": bad chapter id" } end
  local url = p.url or (SITE .. "/manga/" .. slug .. "/" .. id:gsub("^ch", "chapter-") .. "/")
  local h, e = get(url)
  if not h then return { ok = false, error = e } end
  local out, seen = {}, {}
  for src in h:gmatch('<img[^>]+data%-src="([^"]+)"') do
    local v = abs(src)
    if v ~= "" and (v:find("/uploads/") or v:find("cdn%.", 1, false)) and not v:find("logo") and not v:find("cursor") and not seen[v] then seen[v] = true; out[#out+1] = v end
  end
  if #out == 0 then
    for src in h:gmatch('<img[^>]+src="([^"]+)"') do
      local v = abs(src)
      if v ~= "" and (v:find("/uploads/") or v:find("cdn%.", 1, false)) and not v:find("logo") and not v:find("cursor") and not seen[v] then seen[v] = true; out[#out+1] = v end
    end
  end
  if #out == 0 then
    for raw in h:gmatch('"image"%s*:%s*"([^"]+)"') do
      local v = abs((raw:gsub("\\/", "/")))
      if not seen[v] then seen[v] = true; out[#out+1] = v end
    end
  end
  if #out == 0 then return { ok = false, error = ID .. ": no pages" } end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages }
function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = ID .. ": unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
