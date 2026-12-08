-- MangaMikan (mangamikan.com). Envelope { ok, data | error }.
local host_url = "https://mangamikan.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"

local function fetch(url)
  local ok, body = pcall(host.http.fetch_body, url, { timeout_ms = 30000, user_agent = UA })
  if not ok or type(body) ~= "string" or #body == 0 then
    return nil
  end
  return body
end

local function strip(s)
  return host.text.strip_html(tostring(s or "")):gsub("^%s+", ""):gsub("%s+$", "")
end

local function abs(u)
  u = tostring(u or "")
  if u == "" then
    return ""
  end
  return host.url_abs(host_url, u)
end

-- "Ongoing · 18+ · By Core-Suke, Ayano" -> "Ongoing" (first credit segment
-- that is a status word; the age gate and the byline are not status).
local function credit_status(body)
  local credit = body:match('<p class="book__credit">(.-)</p>')
  if not credit then
    return nil
  end
  for seg in strip(credit):gmatch("[^·]+") do
    local s = seg:gsub("^%s+", ""):gsub("%s+$", "")
    local n = host.text.normalize_status(s)
    if n ~= "unknown" then
      return s
    end
  end
  return nil
end

local function slug_of(p)
  local s = tostring(p.id or p.slug or p.url or p.name or "")
  s = s:gsub("^https?://[^/]+", "")
  s = s:match("/title/([^/]+)") or s:match("^title/([^/]+)") or s
  s = s:gsub("[?#].*$", ""):gsub("^/+", ""):gsub("/+$", "")
  return s
end

local function chapter_id_of(p)
  local s = tostring(p.ch_id or p.chapter or p.id or p.url or "")
  s = s:match("/read/(%d+)") or s:match("(%d+)$") or s
  return s:gsub("[^%d].*$", "")
end

local search = function(p)
  local q = tostring(p.q or p.query or p.title or p.name or "")
  local url = host_url .. "/quick-search"
  if q ~= "" then
    url = url .. "?q=" .. host.url_encode(q)
  end
  local body = fetch(url)
  if not body then
    return { ok = false, error = "fetch failed" }
  end
  local ok, doc = pcall(json.decode, body)
  if not ok or type(doc) ~= "table" then
    return { ok = false, error = "invalid JSON body" }
  end
  local rows = doc.data or doc
  local items = {}
  if type(rows) == "table" then
    for _, r in ipairs(rows) do
      if type(r) == "table" then
        local slug = tostring(r.slug or r.id or "")
        local item_url = tostring(r.url or (slug ~= "" and host_url .. "/title/" .. slug or ""))
        items[#items + 1] = {
          id = slug,
          slug = slug,
          name = strip(r.title or r.name or slug),
          cover = abs(r.cover or r.thumbnail or ""),
          url = abs(item_url),
          status = host.text.normalize_status(tostring(r.status or "")),
        }
      end
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end

local detail = function(p)
  local slug = slug_of(p)
  if slug == "" then
    return { ok = false, error = "mangamikan: missing id" }
  end
  local body = fetch(host_url .. "/title/" .. slug)
  if not body then
    return { ok = false, error = "fetch failed" }
  end
  local name = body:match('<meta%s+property="og:title"%s+content="([^"]+)"')
    or body:match('<meta%s+name="twitter:title"%s+content="([^"]+)"')
    or body:match("<h1[^>]*>(.-)</h1>")
    or body:match("<title[^>]*>(.-)</title>")
    or slug
  name = strip(name):gsub("%s*·%s*MANGAMIKAN%s*$", "") -- og:title carries a site suffix
  local desc = body:match('<meta%s+name="description"%s+content="([^"]+)"')
    or body:match('<meta%s+property="og:description"%s+content="([^"]+)"')
    or ""
  local cover = body:match('<meta%s+property="og:image"%s+content="([^"]+)"')
    or body:match('<img[^>]+class="[^"]*cover[^"]*"[^>]+src="([^"]+)"')
    or body:match('<img[^>]+src="([^"]+)"[^>]+class="[^"]*cover[^"]*"')
    or ""
  -- Status lives in the credit line ("Ongoing · 18+ · By Core-Suke, Ayano"),
  -- not in a dt/span field; the older selectors are kept as fallbacks.
  local status = credit_status(body)
    or body:match("<dt[^>]*>%s*Status%s*</dt>%s*<dd[^>]*>(.-)</dd>")
    or body:match('<span[^>]*class="[^"]*status[^"]*"[^>]*>(.-)</span>')
    or ""
  local tags = {}
  for t in body:gmatch('<a[^>]+href="[^"]*/genre/[^"]*"[^>]*>(.-)</a>') do
    local s = strip(t)
    if s ~= "" then
      tags[#tags + 1] = s
    end
  end
  return {
    ok = true,
    data = {
      name = name,
      description = strip(desc),
      cover = abs(cover),
      status = host.text.normalize_status(status),
      tags = tags,
      url = host_url .. "/title/" .. slug,
    },
  }
end

local chapters = function(p)
  local slug = slug_of(p)
  if slug == "" then
    return { ok = false, error = "mangamikan: missing id" }
  end
  local body = fetch(host_url .. "/title/" .. slug)
  if not body then
    return { ok = false, error = "fetch failed" }
  end
  local out = {}
  for block in body:gmatch("<li%s+data%-chapter%-row.-</li>") do
    local cid = block:match('data%-chapter%-id="(%d+)"') or block:match("/read/(%d+)")
    local href = block:match('href="([^"]+)"') or (cid and host_url .. "/read/" .. cid or "")
    local title = block:match('class="chapterlist__name"[^>]*>(.-)</span>')
      or block:match('data%-filter%-text="([^"]*)"')
      or ""
    title = strip(title)
    if title == "" and cid then
      title = "Chapter " .. cid
    end
    local when = block:match('<time%s+datetime="([^"]*)"') or block:match('<time[^>]+datetime="([^"]*)"')
    local num = host.text.chapter_num(title) or tonumber(title:match("(%d+%.?%d*)")) or 0
    if cid then
      out[#out + 1] = {
        id = cid,
        number = num,
        title = title,
        url = abs(href ~= "" and href or host_url .. "/read/" .. cid),
        release_at = when,
      }
    end
  end
  table.sort(out, function(a, b)
    return a.number < b.number
  end)
  return { ok = true, data = out }
end

local pages = function(p)
  local cid = chapter_id_of(p)
  if cid == "" then
    return { ok = false, error = "mangamikan: missing chapter id" }
  end
  local body = fetch(host_url .. "/read/" .. cid)
  if not body then
    return { ok = false, error = "fetch failed" }
  end
  local out, seen = {}, {}
  local urls = {}
  local function add(u)
    u = abs(u)
    if u ~= "" and u:find("/mangas/", 1, true) and not seen[u] then
      seen[u] = true
      urls[#urls + 1] = u
    end
  end
  for u in body:gmatch('src="([^"]+)"') do
    add(u)
  end
  for u in body:gmatch('data%-src="([^"]+)"') do
    add(u)
  end
  table.sort(urls, function(a, b)
    local an = tonumber(tostring(a):match("/p(%d+)")) or 0
    local bn = tonumber(tostring(b):match("/p(%d+)")) or 0
    if an ~= bn then
      return an < bn
    end
    return a < b
  end)
  for _, u in ipairs(urls) do
    out[#out + 1] = u
  end
  return { ok = true, data = out }
end

-- The site's quick-search is title-only and returns no genre list, so tag
-- chips would be a lie: answer empty rather than let the host log a miss.
local genres = function(_)
  return { ok = true, data = {} }
end

local M = { search = search, chapters = chapters, pages = pages, detail = detail, genres = genres }

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "mangamikan: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
