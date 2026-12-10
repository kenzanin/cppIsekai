-- mangafreak.me (ww3): HTML scraping, ported from goIsekai's Lua plugin
-- (same regexes, cppIsekai ABI). Envelope { ok, data | error }.
local host_url = "https://ww3.mangafreak.me"

local function fetch(url)
  local ok, body = pcall(host.http.fetch_body, url, { timeout_ms = 30000 })
  if not ok or type(body) ~= "string" or #body == 0 then return nil end
  return body
end

local function strip(s) return host.text.strip_html(tostring(s or "")) end

local chnum = function(s, id) return tonumber(s:match("Chapter%s+(%d+%.?%d*)")) or tonumber(id:match("_(%d+)$")) or 0 end

local search = function(p)
  local q = tostring(p.title or p.query or p.q or "")
  if q == "" then return { ok = true, data = { items = {}, total = 0 } } end
  local body = fetch(host_url .. "/Find/" .. q:gsub("%s+", "_"))
  if not body then return { ok = false, error = "fetch failed" } end
  local items, seen = {}, {}
  -- result blocks link /Manga/<Slug> with the title as link text; cover via
  -- lazy data-src when present, else the site's slug-derived image URL.
  for href, title in body:gmatch('href="(/[Mm]anga/[^"]+)"[^>]*>%s*([^<]+)%s*</a>') do
    local slug = href:match("/[Mm]anga/([^/%?]+)")
    if slug and not seen[slug] and #title > 1 then
      seen[slug] = true
      table.insert(items, {
        id = slug,
        name = strip(title),
        cover = string.format("https://images.mangafreak.me/manga_images/%s.jpg", slug:lower()),
        url = host_url .. "/Manga/" .. slug,
      })
    end
  end
  -- ponytail: site ignores ?page=<n> (byte-identical body), so one request has
  -- every row; report pages=1 instead of advertising 4 dead pager links.
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end

local detail = function(p)
  local slug = tostring(p.id or p.slug)
  local body = fetch(host_url .. "/Manga/" .. slug)
  if not body then return { ok = false, error = "fetch failed" } end
  local data_block = body:match('class="manga_series_data">(.-)</div>%s*</div>') or ""
  -- row values are plain divs: "This is ..." / "Written By ..." / "Illustrated By ..."
  local rows = {}
    for d in data_block:gmatch("<div[^>]*>(.-)</div>") do rows[#rows + 1] = strip(d) end
  local function row(label)
    for _, v in ipairs(rows) do
      if v:lower():sub(1, #label) == label:lower() then
        return strip(v:sub(#label + 1):gsub("^%s*:%s*", ""))
      end
    end
  end
  local status = row("This is") or ""
  status = status:gsub("%s+series%s*$", "")
  -- host owns the status vocabulary: "On Going" -> "Ongoing"
  status = host.text.normalize_status(status)
  local img_block = body:match('class="manga_series_image">(.-)</div>') or ""
  local genre_block = body:match('class="series_sub_genre_list">(.-)</div>') or ""
  local desc_block = body:match('class="manga_series_description">.-<p>(.-)</p>')
    or body:match('class="manga_series_description">(.-)</div>')
  local tags = {}
    for g in genre_block:gmatch("<a[^>]*>([^<]+)</a>") do
    local name = strip(g)
    if name ~= "" then table.insert(tags, name) end
  end
  return { ok = true, data = {
    id = slug,
    name = strip(body:match("<h1>([^<]+)</h1>") or slug:gsub("_", " ")),
    status = status,
    author = row("Written by") or row("Written By"),
    artist = row("Illustrated by") or row("Illustrated By"),
    cover = img_block:match('<img[^>]*src="([^"]*)"'),
    tags = tags,
    description = strip(desc_block or ""),
  } }
end

local chapters = function(p)
  local slug = tostring(p.id or p.slug)
  local body = fetch(host_url .. "/Manga/" .. slug)
  if not body then return { ok = false, error = "fetch failed" } end
  -- authoritative list = manga_series_list TABLE (oldest-first); the
  -- series_sub_chapter_list block only has the latest ~4, so anchor on the table.
  local block = body:match('class="manga_series_list">(.-)</table>') or body
  local out, seen = {}, {}
  for href, name in block:gmatch('href="([^"]*Read1_[^"]+)"[^>]*>([^<]+)</a>') do
    local ch_path = href:match("/Read1_(.+)")
    local id = slug .. ":" .. (ch_path or name)
    if not seen[id] then
      seen[id] = true
      table.insert(out, { id = id, number = chnum(strip(name), id), title = strip(name), url = host_url .. href })
    end
  end
  -- ABI order (REQ-PLUGINS-CHAPTERS-ASC): ascending by number, chapter 1 first;
  -- a sort beats reversing whatever order the site happened to render.
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

local pages = function(p)
  local cid = tostring(p.id or p.chapter) -- "SLUG:Read1_SLUG_CH_N"
  local ch_path = cid:match(":(.+)$")
  local body = fetch(string.format("%s/Read1_%s", host_url, ch_path))
  if not body then return { ok = false, error = "fetch failed" } end
  local out = {}
  -- ABI: pages[] is a flat array of url strings (objects break host pages_urls).
  for src in body:gmatch('<img[^>]*id="gohere"[^>]*src="([^"]*)"') do
    table.insert(out, src)
  end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "mangafreak: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
