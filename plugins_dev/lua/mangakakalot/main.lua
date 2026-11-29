-- mangakakalot: madara-family HTML (mangakakalot.com/.gg share layout).
-- NOTE: origin had a bad night (522 / CF challenge) during porting; parsers
-- follow the long-stable mangakakalot markup. Verify pending origin recovery.
local host_url = "https://mangakakalot.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 Chrome/131 Safari/537.36"

local function fetch(url)
  local ok, body = pcall(host.http.fetch_body, url, { user_agent = UA, timeout_ms = 30000 })
  if not ok or type(body) ~= "string" or #body == 0 then return nil end
  return body
end

local function strip(s)
  s = s:gsub("<[^>]+>", ""):gsub("&nbsp;", " "):gsub("&amp;", "&"):gsub("&quot;", '"'):gsub("&#39;", "'")
  return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end

local search = function(p)
  local q = tostring(p.q or p.query or "")
  if q == "" then return { ok = true, data = { items = {}, total = 0 } } end
  local body = fetch(host_url .. "/search/story/" .. q:gsub("%s+", "_"))
  if not body then return { ok = false, error = "fetch failed" } end
  local items, seen = {}, {}
  -- classic result rows: div.story_item > a[title] + img + spans
  for href, title in body:gmatch('href="([^"]-/[Mm]anga/[^"]+)"[^>]*title="([^"]+)"') do
    local slug = href:match("/([Mm]anga/[^/%?]+)$") or href:match("/([^/%?]+)$")
    if slug and not seen[slug] then
      seen[slug] = true
      table.insert(items, { id = slug, name = strip(title), url = href,
        cover_url = "" })
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end

local detail = function(p)
  local slug = tostring(p.id or p.slug)
  local body = fetch(host_url .. "/manga/" .. slug)
  if not body then return { ok = false, error = "fetch failed" } end
  local info = body:match('class="manga%-info%-text">(.-)</ul>') or ""
  local function row(label) return strip(info:match(label .. "%s*</span>%s*(.-)<")) end
  local tags = {}
  for g in body:gmatch('genres[^>]*>(.-)</td>') do
    for name in g:gmatch("<a[^>]*>([^<]+)</a>") do table.insert(tags, strip(name)) end
  end
  return { ok = true, data = {
    id = slug,
    name = strip(body:match("<title>([^|]+)") or slug:gsub("_", " ")),
    status = row("status") or "",
    author = row("author") or "",
    cover_url = body:match('class="manga%-info%-picture.-src="([^"]+)"'),
    description = strip(body:match('id="noidungmua">(.-)</div>') or body:match('id="panel%-story%-description"(.-)</div>') or ""),
    tags = tags,
  } }
end

local chapters = function(p)
  local slug = tostring(p.id or p.slug)
  local body = fetch(host_url .. "/manga/" .. slug)
  if not body then return { ok = false, error = "fetch failed" } end
  local block = body:match('chapter%-list(.-)$') or body
  local out, seen = {}, {}
  for href, name in block:gmatch('href="([^"]-/chapter/[^"]+)"[^>]*>([^<]+)</a>') do
    local id = href:match("/([^/%?]+)/([^/%?]+)$")
    local full = href:match("/([^/%?]+/[^/%?]+)$") or href
    if not seen[full] then
      seen[full] = true
      table.insert(out, { id = full,
        number = tonumber(name:match("(%d+%.?%d*)%s*$")) or tonumber(name:match("Chapter%s+(%d+%.?%d*)")) or 0,
        title = strip(name), url = href })
    end
  end
  table.sort(out, function(a, b) return (a.number or 0) > (b.number or 0) end)
  return { ok = true, data = out }
end

local pages = function(p)
  local cid = tostring(p.id or p.chapter)
  local body = fetch(host_url .. "/manga/" .. cid)
  if not body then return { ok = false, error = "fetch failed" } end
  local out = {}
  for src in body:gmatch('<img[^>]*class="img%-loading[^>]*src="([^"]*)"') do
    table.insert(out, { url = src })
  end
  if #out == 0 then
    for src in body:gmatch('container%-chapter%-reader.-<img[^>]*src="([^"]*)"') do
      table.insert(out, { url = src })
    end
  end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "mangakakalot: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
