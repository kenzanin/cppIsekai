-- Mangago (mangago.me): server-rendered HTML. It answers plain wreq profiles
-- directly (the CF gate that the old comment claimed is not in front of the
-- HTML paths any more); the okhttp4 profile is pinned because it is the one
-- measured to clear every path (search, detail, chapters). No renderer. Page
-- images are MD5 hashes of "<manga>/<chapter>/<n>" on
-- iweb_<host>.mangapicgallery.com; the host index (the /56 segment for
-- nml_chapter-51) is site state, so the reader HTML is fetched once and its
-- own <img src> supplies that prefix. Envelope { ok, data | error }.
local SITE = "https://www.mangago.me"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local FETCH = { profile = "ok_http4_12", user_agent = UA, timeout_ms = 45000 }
local MAXCH = 3000 -- ponytail: chapter cap; the table can hold thousands

-- find1 wrapper: subject first, pattern second (odin/anisascans convention).
local function find1(s, pattern)
  return host.re2.capture(pattern, tostring(s or ""))
end

local function html(url)
  local res, err = host.http.fetch(url, FETCH)
  if err ~= nil or not res then
    return nil, "mangago: fetch failed: " .. tostring(err)
  end
  if res.status ~= 200 then
    return nil, "mangago: upstream status " .. tostring(res.status)
  end
  return res.body, nil
end

local function strip(s)
  return host.text.strip_html(tostring(s or "")):gsub("%s+", " "):gsub("^%s+", ""):gsub("%s+$", "")
end

local function slug_of(href)
  return find1(href or "", [[/read-manga/([^/?#"]+)]])
end

local function abs_url(href)
  if not href or href == "" then return "" end
  if href:find("^https?://") then return href end
  if href:find("^/") then return SITE .. href end
  return SITE .. "/" .. href
end

local function chapter_id(href)
  return find1(href or "", [[/read-manga/[^/]+/([^/]+/[^/]+)]])
end

local search = function(p)
  local q = strip(p.q or p.query or p.title or p.name or "")
  if q == "" then
    return { ok = true, data = { items = {}, total = 0, pages = 1 } }
  end
  local page = math.max(1, tonumber(p.page) or 1)
  local url = SITE .. "/r/l_search/?name=" .. host.url_encode(q) .. "&page=" .. page
  local body, err = html(url)
  if not body then
    return { ok = false, error = err }
  end
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li>\s*<div class="box[^"]*">(.*?)</div>\s*</div>\s*</div>]], body)) do
    local block = m[2]
    local href = find1(block, [[href="(https://[^"]*/read-manga/[^"]+)"]])
    if href then
      local slug = slug_of(href)
      if slug and not seen[slug] then
        seen[slug] = true
        local cover = find1(block, [[<img[^>]+src="([^"]+)"]]) or ""
        local name = strip(find1(block, [[(?s)<h2[^>]*>.*?<a[^>]*>(.*?)</a>]]) or slug:gsub("_", " "))
        items[#items + 1] = { id = slug, name = name, cover = cover, url = href }
      end
    end
  end
  if #items == 0 then
    -- fallback: grab any /read-manga/ links with images in search results
    for _, m in ipairs(host.re2.find_all([[(?s)<a href="([^"]*/read-manga/[^"]+)"[^>]*>\s*<img[^>]+src="([^"]+)]], body)) do
      local href, cover = m[2], m[3]
      if href and href:find("/read-manga/") then
        local full_href = href:find("^https://") and href or (SITE .. href)
        local slug = slug_of(full_href)
        if slug and not seen[slug] then
          seen[slug] = true
          items[#items + 1] = { id = slug, name = slug:gsub("_", " "), cover = cover, url = full_href }
        end
      end
    end
  end
  local total = tonumber(find1(body, [[Total:\s*(\d+)]]) or "") or #items
  local pages = tonumber(find1(body, [[class="pagination" total="(\d+)"]]) or "") or 1
  return { ok = true, data = { items = items, total = total, pages = pages } }
end

local detail = function(p)
  local slug = tostring(p.id or p.slug or "")
  if slug == "" then
    return { ok = false, error = "mangago: no id" }
  end
  local body, err = html(SITE .. "/read-manga/" .. slug .. "/")
  if not body then
    return { ok = false, error = err }
  end
  local info = find1(body, [[(?s)id="information">(.*?)id="interest_sectl"]]) or body
  local tags = {}
  local genre = find1(info, [[(?s)Genre\(s\):(.*?)</tr>]]) or ""
  for _, g in ipairs(host.re2.find_all([[<a[^>]*href="[^"]*/genre/[^"]*"[^>]*>([^<]+)</a>]], genre)) do
    local n = strip(g[2] or g[1])
    if n ~= "" then
      tags[#tags + 1] = n
    end
  end
  local authors = {}
  local arow = find1(info, [[(?s)Author:\s*</label>(.*?)</tr>]]) or ""
  for _, a in ipairs(host.re2.find_all([[<a[^>]*>([^<]+)</a>]], arow)) do
    local n = strip(a[2] or a[1])
    if n ~= "" then
      authors[#authors + 1] = n
    end
  end
  return { ok = true, data = {
    id = slug,
    name = strip(find1(body, [[(?s)<h1[^>]*>\s*(.*?)\s*</h1>]]) or slug:gsub("_", " ")),
    cover = find1(info, [[<img[^>]+src="([^"]+)"]]) or find1(body, [[og:image" content="([^"]+)"]]) or "",
    description = strip(find1(body, [[(?s)<div class="manga_summary">(.*?)</div>]]) or ""),
    status = host.text.normalize_status(strip(find1(info, [[(?s)Status:\s*</label>(.*?)</tr>]]) or "")),
    tags = tags,
    authors = authors,
    url = abs_url(SITE .. "/read-manga/" .. slug .. "/"),
  } }
end

local chapters = function(p)
  local slug = tostring(p.id or p.slug or "")
  if slug == "" then
    return { ok = false, error = "mangago: no id" }
  end
  local body, err = html(SITE .. "/read-manga/" .. slug .. "/")
  if not body then
    return { ok = false, error = err }
  end
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[(?s)<a\s+class="chico" href="([^"]+)">(.*?)</a>]], body)) do
    local href, label = m[2], strip(m[3])
    local cid = chapter_id(href)
    if cid and not seen[cid] then
      seen[cid] = true
      out[#out + 1] = {
        id = slug .. ":" .. cid,
        number = host.text.chapter_num(label) or 0,
        title = label,
        url = abs_url(href),
      }
      if #out >= MAXCH then break end
    end
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return { ok = true, data = out }
end

local pages = function(p)
  local composite = tostring(p.id or p.chapter or "")
  local slug, ch = composite:match("^([^:]+):(.+)$")
  if not slug or not ch then
    return { ok = false, error = "mangago: chapter id must be slug:uu/chapter" }
  end
  local body, err = html(SITE .. "/read-manga/" .. slug .. "/" .. ch .. "/")
  if not body then
    return { ok = false, error = err }
  end
  local src = find1(body, [[(?s)id="pic_container"[^>]*>.*?<img[^>]+src="([^"]+)"]])
  if not src then
    return { ok = false, error = "mangago: no page images for " .. composite }
  end
  local base, hash = src:match("^(.-/)([%w]+)%.%w+$")
  if not base then
    return { ok = false, error = "mangago: unexpected image url " .. src }
  end
  local ext = src:match("%.(%w+)$")
  local count = tonumber(find1(body, [[total_pages=(\d+)]]) or "") or 0
  if count < 1 then
    count = 1
  end
  local first = tonumber(find1(body, [[current_page=(\d+)]]) or "") or 1
  local chapter = ch:gsub("^[^/]+/", "")
  local out = {}
  for n = first, count do
    out[#out + 1] = base .. host.crypto.md5_hex(slug .. "/" .. chapter .. "/" .. n) .. "." .. ext
  end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages }
function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "mangago: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
