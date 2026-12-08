-- readmanga.cc: custom Tailwind front-end over a WordPress back-end, fully
-- server-rendered (no AJAX chapter endpoint -- the whole chapter list ships
-- inside the detail page). Envelope { ok, data | error }.
--
-- Verified shapes (2026-12-07):
--   search   /browse?title=<q>&page=N            -> result cards
--   genre    /browse/genre/<slug>?page=N         -> same card markup
--   detail   /manga/<slug>                       -> h1, cover, author, status, tags, meta desc
--   chapters detail page anchors data-chapter="N" (fractions allowed: 27.5)
--   pages    /read/<slug>/chapter-<token>        -> <img alt="... page N" src=...>
--   genres   /browse/genre                       -> JSON-LD ItemList (93 entries)
local BASE = "https://readmanga.cc"

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

-- Every listing card (browse, genre archive, search) is one anchor shape:
--   <a href=".../manga/<slug>" title="T" ...> <img ... src="cover">
local CARD = [[(?s)<a\s+[^>]*?href="[^"]*/manga/([^"/]+)"[^>]*?title="([^"]*)"[^>]*>\s*<img[^>]*?src="([^"]+)"]]

local function parse_cards(body)
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(CARD, body)) do
    local slug = m[2]
    if slug and slug ~= "" and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = { id = slug, name = clean(m[3]), cover = trim(m[4]) }
    end
  end
  return items
end

-- The site pages 10 cards at a time; report the real page count so the search
-- page does not derive it from total/12.
local function page_count(body, fallback)
  local last = 0
  for _, m in ipairs(host.re2.find_all([[page=(\d+)]], body)) do
    local n = tonumber(m[2]) or 0
    if n > last then
      last = n
    end
  end
  return last > 0 and last or fallback
end

local function result_total(body)
  local raw = host.re2.capture([[of\s*<span[^>]*>(\d+)</span>\s*results]], body)
  return tonumber(raw or "") or 0
end

-- ── search ──────────────────────────────────────────────────────────────────
-- The site ignores ?title= on genre archives and offers no combined filter, so
-- a typed query wins and a bare genre selection falls back to the archive.
local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  local genres = params.tags or params.genres or {}
  if type(genres) == "string" then
    genres = {}
    for name in (params.tags or params.genres):gmatch("[^,]+") do
      genres[#genres + 1] = trim(name)
    end
  end

  local url
  if q == "" and type(genres) == "table" and #genres > 0 then
    -- Every archive slug is the lowercase genre name (verified for all 93).
    url = BASE .. "/browse/genre/" .. host.url_encode(string.lower(trim(genres[1])))
  else
    url = BASE .. "/browse?title=" .. host.url_encode(q)
  end
  url = url .. (url:find("?", 1, true) and "&" or "?") .. "page=" .. tostring(page)

  local body, err = host.http.fetch_body(url)
  if not body then
    return { ok = false, error = err or "readmanga: search failed" }
  end

  local items = parse_cards(body)
  local total = result_total(body)
  if total == 0 then
    total = #items
  end
  return { ok = true, data = { items = items, total = total, pages = page_count(body, 1) } }
end

-- ── detail ──────────────────────────────────────────────────────────────────
local function detail(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "readmanga: missing id" }
  end
  local body, err = host.http.fetch_body(BASE .. "/manga/" .. slug)
  if not body then
    return { ok = false, error = err or "readmanga: detail failed" }
  end

  local tags, seen = {}, {}
  for _, t in ipairs(host.re2.find_all([[<a[^>]*href="[^"]*/browse/genre/[^"]*"[^>]*>\s*([^<]+?)\s*</a>]], body)) do
    local name = clean(t[2])
    if name ~= "" and not seen[name] then
      seen[name] = true
      tags[#tags + 1] = name
    end
  end

  local authors = {}
  local author = clean(host.re2.capture([[Author:\s*<b>([^<]*)</b>]], body) or "")
  if author ~= "" and author:lower() ~= "n/a" then
    authors[1] = author
  end

  local status = "unknown"
  local raw_status = host.re2.capture([[Status</h3>\s*<p[^>]*>\s*([^<]+)]], body)
  if raw_status then
    status = host.text.normalize_status(trim(raw_status))
  end

  -- Site-authored prose; the summary tab carries the same text with markup.
  local description = clean(host.re2.capture([[<meta name="description" content="([^"]*)"]], body) or "")
  if description == "" then
    local prose = host.re2.capture([[id="summary"[^>]*>\s*<div class="prose[^"]*">(.*?)</div>]], body) or ""
    description = host.text.strip_html(prose):gsub("%s+", " ")
  end

  return {
    ok = true,
    data = {
      id = slug,
      name = clean(host.re2.capture([[<h1[^>]*>\s*([^<]+?)\s*</h1>]], body) or ""),
      cover = trim(host.re2.capture([[<img[^>]*class="max-h-72[^"]*"[^>]*src="([^"]+)"]], body) or ""),
      status = status,
      tags = tags,
      release_at = 0,
      description = description,
      authors = authors,
      artists = {},
      url = BASE .. "/manga/" .. slug,
    },
  }
end

-- ── chapters ────────────────────────────────────────────────────────────────
-- One anchor per chapter, newest first, with the relative date right after it.
local CHAPTER = [[(?s)<a[^>]*data-chapter="([^"]+)"[^>]*href="[^"]*/read/[^/]+/chapter-([^"]+)"[^>]*>(.*?)</a>]]

local function chapters(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = true, data = {} }
  end
  local body, err = host.http.fetch_body(BASE .. "/manga/" .. slug)
  if not body then
    return { ok = false, error = err or "readmanga: chapters failed" }
  end

  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(CHAPTER, body)) do
    local token = m[3]
    if token and token ~= "" and not seen[token] then
      seen[token] = true
      out[#out + 1] = {
        id = slug .. ":" .. token,
        number = tonumber(m[2]) or host.text.chapter_num("Chapter " .. token) or 0,
        title = "Chapter " .. token,
        release_at = host.text.date_epoch(clean(host.re2.capture([[<p[^>]*>\s*([^<]+?)\s*</p>]], m[4]) or "")) or 0,
        pages = 0,
      }
    end
  end

  table.sort(out, function(a, b)
    return (a.number or 0) < (b.number or 0)
  end)
  return { ok = true, data = out }
end

-- ── pages ───────────────────────────────────────────────────────────────────
local function pages(params)
  local composite = trim(params.id or "")
  local slug, token = composite:match("^([^:]+):(.+)$")
  if not slug or not token then
    return { ok = false, error = "readmanga: chapter id must be slug:token, got " .. composite }
  end
  local body, err = host.http.fetch_body(BASE .. "/read/" .. slug .. "/chapter-" .. token)
  if not body then
    return { ok = false, error = err or "readmanga: pages failed" }
  end

  local out = {}
  for _, src in ipairs(host.re2.find_all([[<img[^>]*alt="[^"]*page \d+"[^>]*src="([^"]+)"]], body)) do
    local url = trim(src[2])
    if url ~= "" then
      out[#out + 1] = url
    end
  end
  if #out == 0 then
    return { ok = false, error = "readmanga: chapter " .. token .. " has no pages yet" }
  end
  return { ok = true, data = out }
end

-- ── genres ──────────────────────────────────────────────────────────────────
-- The archive index ships a schema.org ItemList of every genre (93 today), so
-- the list never goes stale the way a hard-coded table would.
local function genres()
  local body, err = host.http.fetch_body(BASE .. "/browse/genre")
  if not body then
    return { ok = false, error = err or "readmanga: genres failed" }
  end
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(
    [["name":"([^"]+)","url":"https://readmanga\.cc/browse/genre/([^"]+)"]], body)) do
    local name = clean(m[2])
    if name ~= "" and not seen[name] then
      seen[name] = true
      out[#out + 1] = name
    end
  end
  return { ok = true, data = out }
end

-- ── dispatcher ──────────────────────────────────────────────────────────────
local methods = {
  search = search,
  detail = detail,
  chapters = chapters,
  pages = pages,
  genres = genres,
}

function handle(req)
  local fn = methods[req.method]
  if fn == nil then
    return { ok = false, error = "readmanga: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
