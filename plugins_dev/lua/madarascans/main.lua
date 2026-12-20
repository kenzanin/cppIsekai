-- madarascans.net: TS "mangareader" child theme. search=/?s=<q> (paged via /page/N/?s=),
-- chapters on /series/<slug>/ (<slug>-chapter-N links), pages from inline "images":[...] JSON.
local SITE = "https://madarascans.net"

-- tag strip + entity decode is host.text.strip_html (source of truth); the
-- local part is only the whitespace collapse the site's markup needs.
local function clean(s)
  if not s then return "" end
  return (host.text.strip_html(s):gsub("%s+", " "))
end

local function enc(s)
  return (tostring(s or ""):gsub("[^%w]", function(c) return string.format("%%%02X", string.byte(c)) end))
end

local function get(u)
  local body, err = host.http.fetch_body(u, { timeout_ms = 30000 })
  if not body or #body == 0 then return nil, "madarascans: fetch failed " .. tostring(err) end
  return body
end

local M = {}

function M.search(p)
  local q = tostring(p.title or p.query or p.q or "")
  local page = math.max(1, tonumber(p.page) or 1)
  local base
  if q == "" then
    base = page > 1 and (SITE .. "/series/page/" .. page .. "/") or (SITE .. "/series/")
  else
    base = page > 1 and (SITE .. "/page/" .. page .. "/?s=" .. enc(q)) or (SITE .. "/?s=" .. enc(q))
  end
  local body, err = get(base)
  if not body then return { ok = false, error = err } end
  local pages = page
  for n in body:gmatch('href="[^"]*/page/(%d+)/') do pages = math.max(pages, tonumber(n) or 1) end
  local items, seen = {}, {}
  local pos = 1
  while true do
    local start = body:find('class="bsx"', pos)
    if not start then break end
    local stop = body:find('class="bsx"', start + 1) or (#body + 1)
    local seg = body:sub(start, stop - 1)
    pos = stop
    local slug = seg:match('/series/([^/"]+)/"')
    if slug and slug ~= "" and not seen[slug] then
      seen[slug] = true
      local title = clean(seg:match('title="([^"]+)"') or "")
      if title == "" then title = slug:gsub("%-", " ") end
      local img = seg:match('src="(http[^"]+)"') or ""
      items[#items + 1] = { id = slug, name = title, cover = img }
    end
  end
  return { ok = true, data = { items = items, total = #items, pages = pages } }
end

function M.detail(p)
  local id = tostring(p.id or "")
  if id == "" then return { ok = false, error = "madarascans: empty id" } end
  local body, err = get(SITE .. "/series/" .. id .. "/")
  if not body then return { ok = false, error = err } end
  local title = clean(body:match('<h1[^>]*>(.-)</h1>'))
  if title == "" then title = id:gsub("%-", " ") end
  local genres, gseen = {}, {}
    for raw in body:gmatch('href="[^"]*/genres/[^"]*"[^>]*>([^<]-)<') do
      local g = clean(raw)
      local gl = g:lower()
      if g ~= "" and not gseen[gl] then gseen[gl] = true; genres[#genres + 1] = g end
    end
  -- Status row is absent on this theme; host decides the canonical word.
  local st = body:match('<h1>%s*Status%s*</h1>%s*<i>([^<]-)</i>') or ""
  return { ok = true, data = {
    id = id,
    name = title,
    cover = body:match('property="og:image" content="([^"]+)"')
              or body:match('style="background%-image:%s*url%("([^"]+)"%;"')
              or body:match("style=\"background%-image:%s*url%('([^']+)'%);\"") or "",
    status = host.text.normalize_status(st),
    tags = genres,
    authors = {},
    artists = {},
    description = clean(body:match('itemprop="description">(.-)</div>') or ""),
    url = SITE .. "/series/" .. id .. "/",
  } }
end

function M.chapters(p)
  local id = tostring(p.id or "")
  if id == "" then return { ok = true, data = {} } end
  local body, err = get(SITE .. "/series/" .. id .. "/")
  if not body then return { ok = false, error = err } end
  local out, seen = {}, {}
for href in body:gmatch('href="([^"]+chapter%-[%d%.%-]+)/?') do
    if not seen[href] and href:find(id .. "-chapter", 1, true) then
      seen[href] = true
      local tail = href:match("chapter%-([^/]+)$") or ""
      local num = tonumber(tail:match("^(%d+%.?%d*)")) or 0
      local label = "Chapter " .. tail:gsub("%-", ".")
      out[#out + 1] = { id = href, manga_id = id, number = num, title = label, url = href }
    end
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return { ok = true, data = out }
end

function M.pages(p)
  local cid = tostring(p.id or p.chapter_id or "")
  if cid == "" or not cid:find("chapter", 1, true) then return { ok = false, error = "madarascans: bad chapter id" } end
  local url = cid:find("^https?://") and cid or SITE .. "/" .. cid
  local body, err = get(url)
  if not body then return { ok = false, error = err } end
  local blob = body:match('"images":%[(.-)%]')
  local out = {}
  if blob then
    for src in blob:gmatch('"([^"]+)"') do
      out[#out + 1] = (src:gsub("\\/", "/"))
    end
  end
  if #out == 0 then
    for tag in body:gmatch("<img[^>]*>") do
      local src = tag:match('src="([^"]+)"')
      if src and src:find("/wp%-content/uploads/", 1, true) and not src:find("resize=")
        and not src:find("logo") and not src:find("x32") and not src:find("x192") then
        out[#out + 1] = src
      end
    end
  end
  if #out == 0 then return { ok = false, error = "madarascans: no pages for " .. cid } end
  return { ok = true, data = out }
end

function M.genres()
  local body, err = get(SITE .. "/series/")
  if not body then return { ok = false, error = err } end
  local out, seen = {}, {}
  for name in body:gmatch('for="genre%-%d+"[^>]*>([^<]-)<') do
    local n = clean(name)
    local slug = n:lower():gsub("%s+", "-")
    if n ~= "" and not seen[slug] then
      seen[slug] = true
      out[#out + 1] = n -- ABI genres[] is a string; UI renders x-text=g directly
    end
  end
  return { ok = true, data = out }
end

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "madarascans: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
