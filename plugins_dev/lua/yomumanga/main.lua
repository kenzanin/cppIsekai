-- Yomu-Manga (yomu-manga.com), DLE manga catalogue + reader.
-- The site fronts every path with a JS proof-of-work interstitial (/livehash.js,
-- SHA-256 nonce with 00 prefix) and a one-hour cookie. A plain wreq request
-- lands on the challenge; the host browser solves it once, seed-jar pours the
-- solved cookie into the plugin jar, and host.http then serves pages/images.
local BASE = "https://yomu-manga.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local seeded = false

local function trim(s)
  return (tostring(s or ""):gsub("^%s+", ""):gsub("%s+$", ""))
end

local function intstr(v)
  local n = tonumber(v)
  if n then
    return string.format("%.0f", n)
  end
  return tostring(v or "")
end

local function strip(s)
  return trim(host.text.strip_html(tostring(s or "")))
end

local function abs(u)
  u = tostring(u or "")
  if u == "" then
    return ""
  end
  return host.url_abs(BASE, u)
end

local function is_challenge(body)
  if type(body) ~= "string" or #body < 50 then
    return true
  end
  if body:match("^%s*{") or body:match("^%s*%[") then
    return false
  end
  if body:find("livehash.js", 1, true) or body:find("x36673", 1, true) or body:find("<title></title>", 1, true) then
    return true
  end
  if #body < 2000 then
    return true
  end
  return not body:find("<html", 1, true)
end

local function seed_browser(target)
  local url = (type(target) == "string" and target ~= "") and target or (BASE .. "/")
  host.browser.call("goto", { url = url, timeout_ms = 60000 })
  host.browser.call("wait", {
    expression = "location.href.indexOf('yomu-manga.com')!==-1&&!document.querySelector('script[src*=\"livehash\"]')&&document.title!==''",
    timeout_ms = 30000,
  })
  host.browser.call("seed-jar", { plugin = "yomumanga", domain = "yomu-manga" })
end

local function fetch(url)
  local ok, body = pcall(host.http.fetch_body, url, { timeout_ms = 30000, user_agent = UA, cookie = true })
  if ok and not is_challenge(body) then
    return body
  end
  if not seeded then
    seeded = true
    pcall(seed_browser, url)
  else
    -- one more attempt: challenge may have expired mid-session
    pcall(seed_browser, url)
  end
  ok, body = pcall(host.http.fetch_body, url, { timeout_ms = 30000, user_agent = UA, cookie = true })
  if ok and not is_challenge(body) then
    return body
  end
  return nil, body
end

local function slug_of(href)
  local s = tostring(href or "")
  s = s:gsub("^https?://[^/]+/", "")
  s = s:gsub("%.html$", "")
  s = s:gsub("[?#].*$", "")
  return s
end

local function detail_url(slug)
  slug = tostring(slug or "")
  slug = slug:gsub("^https?://[^/]+/", ""):gsub("%.html$", "")
  return BASE .. "/" .. slug .. ".html"
end

local function parse_item(block)
  local href = block:match('<a href="([^"]+%.html)"')
  if not href then
    return nil
  end
  local slug = slug_of(href)
  if slug == "" then
    return nil
  end
  local name = block:match('<p class="readed__title"><a[^>]*>(.-)</a>')
    or block:match('<img[^>]+alt="([^"]*)"')
    or slug
  local cover = block:match('<img[^>]+data%-src="([^"]+)"') or block:match('<img[^>]+src="([^"]+)"') or ""
  local desc = block:match('<ul class="readed__info"><li>(.-)</li>')
  local year = block:match('<div class="readed__meta%-item">(.-)</div>')
  local tags = {}
  local tagpart = block:match('<li><span>Genre:</span>(.-)</li>') or ""
  for g in tagpart:gmatch('/ComicList/g=%d+/[^>]*>(.-)</a>') do
    local t = strip(g)
    if t ~= "" then
      tags[#tags + 1] = t
    end
  end
  return {
    id = slug,
    slug = slug,
    name = strip(name),
    cover = abs(cover),
    url = BASE .. "/" .. slug .. ".html",
    description = strip(desc),
    tags = tags,
    year = trim(year),
    adult = block:find("blur-image", 1, true) ~= nil,
  }
end

local function parse_items(body)
  local items = {}
  local marker = '<div class="readed d-flex short">'
  local pos = 1
  while true do
    local s = body:find(marker, pos, true)
    if not s then
      break
    end
    local nextpos = body:find(marker, s + #marker, true)
    local block = body:sub(s, (nextpos or #body) - 1)
    local it = parse_item(block)
    if it then
      items[#items + 1] = it
    end
    if not nextpos then
      break
    end
    pos = nextpos
  end
  return items
end

local function parse_pages(body, current)
  local pages = current or 1
  for n in body:gmatch('/page/(%d+)/') do
    local v = tonumber(n)
    if v and v > pages then
      pages = v
    end
  end
  return pages
end

local function genre_map()
  local body = fetch(BASE .. "/free-manga/")
  local map = {}
  if not body then
    return map, {}
  end
  local raw = body:match("window%.__XFILTER__%s*=%s*(.-)%s*;%s*</script>")
  if not raw then
    return map, {}
  end
  local ok, doc = pcall(json.decode, raw)
  if not ok or type(doc) ~= "table" then
    return map, {}
  end
  local vals = doc.filter_items and doc.filter_items.g and doc.filter_items.g.values or {}
  local out = {}
  for _, v in ipairs(vals) do
    if type(v) == "table" and v.value then
      local name = strip(v.value)
      if name ~= "" then
        out[#out + 1] = name
        map[string.lower(name)] = v.id
      end
    end
  end
  return map, out
end

local function list_tags(p)
  local tags = p.tags or p.genres
  if type(tags) == "string" then
    local out = {}
    for t in tags:gmatch("[^,]+") do
      out[#out + 1] = trim(t)
    end
    return out
  end
  if type(tags) == "table" then
    return tags
  end
  return {}
end

local search = function(p)
  local q = trim(p.q or p.query or p.title or p.name or "")
  local page = math.max(1, tonumber(p.page) or 1)
  local tags = list_tags(p)
  local url
  if q == "" and #tags > 0 then
    local map = genre_map()
    local ids = {}
    for _, t in ipairs(tags) do
      local id = map[string.lower(trim(t))]
      if id then
        ids[#ids + 1] = tostring(id)
      end
    end
    if #ids == 0 then
      return { ok = true, data = { items = {}, total = 0, pages = 1 } }
    end
    url = BASE .. "/ComicList/g=" .. table.concat(ids, ",") .. "/"
    if page > 1 then
      url = url .. "page/" .. page .. "/"
    end
  elseif q == "" then
    url = BASE .. "/free-manga/"
    if page > 1 then
      url = url .. "page/" .. page .. "/"
    end
  else
    url = BASE .. "/search/" .. host.url_encode(q)
    if page > 1 then
      url = url .. "/page/" .. page .. "/"
    end
  end
  local body = fetch(url)
  if not body then
    return { ok = false, error = "fetch failed" }
  end
  local items = parse_items(body)
  local pages = parse_pages(body, page)
  local total = #items
  local found = body:match("found%s+(%d+)%s+answers")
  if found then
    total = tonumber(found) or #items
  end
  return { ok = true, data = { items = items, total = total, pages = pages } }
end

local detail = function(p)
  local slug = slug_of(p.id or p.slug or p.url or "")
  if slug == "" then
    return { ok = false, error = "yomumanga: missing id" }
  end
  local body = fetch(detail_url(slug))
  if not body then
    return { ok = false, error = "fetch failed" }
  end
  local name = body:match('<meta%s+property="og:title"%s+content="([^"]+)"')
    or body:match('<h1[^>]*>(.-)</h1>')
    or slug
  local alt = body:match('</h1>.-</div><h2[^>]*>(.-)</h2>')
  local desc = body:match('<div class="page__text[^"]*"[^>]*>(.-)</div>') or body:match('<meta%s+property="og:description"%s+content="([^"]+)"') or ""
  local cover = body:match('<meta%s+property="og:image"%s+content="([^"]+)"')
    or body:match('<div class="page__poster[^"]*"[^>]*>%s*<img[^>]+src="([^"]+)"')
    or ""
  local status = body:match('<div>Release type:</div>%s*([^<]+)') or ""
  local tags = {}
  local tagpart = body:match('<div class="page__tags[^"]*"[^>]*>(.-)</div>') or ""
  for g in tagpart:gmatch('/ComicList/g=%d+/[^>]*>(.-)</a>') do
    local t = strip(g)
    if t ~= "" then
      tags[#tags + 1] = t
    end
  end
  return {
    ok = true,
    data = {
      name = strip(name),
      alt_name = strip(alt or ""),
      description = strip(desc),
      cover = abs(cover),
      status = host.text.normalize_status(trim(status)),
      tags = tags,
      url = detail_url(slug),
    },
  }
end

local function iso_date(s)
  s = trim(s)
  local d, m, y = s:match("^(%d+)%.(%d+)%.(%d+)$")
  if d then
    return string.format("%04d-%02d-%02d", tonumber(y), tonumber(m), tonumber(d))
  end
  if s ~= "" then
    local iso = host.text.date_to_iso(s)
    if iso then
      return iso
    end
  end
  return ""
end

local chapters = function(p)
  local slug = slug_of(p.id or p.slug or p.url or "")
  if slug == "" then
    return { ok = false, error = "yomumanga: missing id" }
  end
  local body = fetch(detail_url(slug))
  if not body then
    return { ok = false, error = "fetch failed" }
  end
  local raw = body:match("window%.__DATA__%s*=%s*(.-)%s*;%s*</script>")
  if not raw then
    return { ok = false, error = "yomumanga: chapter data missing" }
  end
  local ok, doc = pcall(json.decode, raw)
  if not ok or type(doc) ~= "table" then
    return { ok = false, error = "yomumanga: chapter data invalid" }
  end
  local news_id = intstr(doc.news_id or "")
  if news_id == "" then
    news_id = slug:match("^(%d+)") or ""
  end
  local out = {}
  for _, c in ipairs(doc.chapters or {}) do
    if type(c) == "table" and c.id then
      local title = strip(c.title or ("Chapter " .. tostring(c.id)))
      local num = host.text.chapter_num(title)
      if not num or num == 0 then
        num = tonumber(c.posi) or 0
      end
      local cid = intstr(c.id)
      out[#out + 1] = {
        id = news_id .. ":" .. cid,
        number = num,
        title = title,
        url = BASE .. "/reader/" .. news_id .. "/" .. cid,
        release_at = iso_date(c.date or ""),
        pages = tonumber(c.pages) or 0,
      }
    end
  end
  table.sort(out, function(a, b)
    if a.number ~= b.number then
      return a.number < b.number
    end
    return a.id < b.id
  end)
  return { ok = true, data = out }
end

local pages = function(p)
  local composite = tostring(p.id or p.ch_id or p.chapter or "")
  local news_id, ch_id = composite:match("^(%d+):(%d+)$")
  if not news_id then
    return { ok = false, error = "yomumanga: chapter id must be news:chapter, got " .. composite }
  end
  local url = BASE .. "/reader/" .. news_id .. "/" .. ch_id .. "?fmt=json"
  local body, raw = fetch(url)
  if not body then
    local reason = "fetch failed"
    if type(raw) == "string" and is_challenge(raw) then
      reason = "blocked by yomu-manga anti-bot challenge (open chapter in browser/cookie seed failed)"
    elseif type(raw) == "string" and raw:find("<html", 1, true) then
      reason = "unexpected HTML response (not reader JSON)"
    end
    return { ok = false, error = "yomumanga: " .. reason }
  end
  local ok, doc = pcall(json.decode, body)
  if not ok or type(doc) ~= "table" then
    local snippet = tostring(body):gsub("%s+", " "):sub(1, 120)
    return { ok = false, error = "yomumanga: invalid reader JSON: " .. snippet }
  end
  local out = {}
  for _, u in ipairs(doc.images or {}) do
    if type(u) == "string" and u ~= "" then
      out[#out + 1] = abs(u)
    end
  end
  if #out == 0 then
    return { ok = false, error = "yomumanga: no pages for " .. composite }
  end
  return { ok = true, data = out }
end

local genres = function(_)
  local _, out = genre_map()
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages, genres = genres }

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "yomumanga: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
