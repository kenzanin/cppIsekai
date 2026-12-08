-- silentquill.net: Next.js App Router site (RSC payload embedded in the HTML,
-- no JSON API). Envelope { ok, data | error }.
--
-- Verified shapes (2026-12-08):
--   search   /search/?q=<q>&genre=<slug>&page=N  -> 24 cards/page, "N results" line
--   detail   /series/<slug>/                    -> h1, aria-label cover button, dl Status, genre links
--   chapters detail page rows <a class="grid h-11"...> "Ch. <!-- -->39" + relative date
--   pages    /<chapter-token>/                  -> pages only inside the RSC payload
--   genres   /search/                           -> <option value="slug">Label (N)</option>
--
-- Every chapter URL is root-level (<slug>-chapter-N/ or <slug>-ch-N/), so the
-- composite id is slug:token and pages() needs no slug lookup.
local BASE = "https://silentquill.net"
local PER_PAGE = 24

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

-- Cards are one anchor shape on search and genre archives:
--   <a class="block" href="/series/<slug>/"><div ...><img src="/img/<b64>?w=320" alt="Title"
-- The cover is a proxy path, so it is made absolute for the cache fetch.
local CARD = [[(?s)<a class="block" href="/series/([^"/]+)/"><div[^>]*>\s*<img[^>]*src="([^"]+)"[^>]*alt="([^"]*)"]]

local function parse_cards(body)
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(CARD, body)) do
    local slug = m[2]
    if slug and slug ~= "" and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = {
        id = slug,
        name = clean(m[4]),
        cover = BASE .. trim(m[3]),
      }
    end
  end
  return items
end

local function result_total(body)
  local raw = host.re2.capture([[([\d,]+)\s*results?]], body)
  if not raw then
    return 0
  end
  return tonumber((raw:gsub(",", ""))) or 0
end

-- Genre slugs come from the site's own filter select: labels do not map
-- mechanically ("Girls' Love" -> girls-love, but "One-shot"/"Oneshot" both
-- exist), so the slug is resolved against the served list.
local function norm(s)
  return (tostring(s or ""):lower():gsub("[^%w]", ""))
end

local function genre_slug(name)
  local body = host.http.fetch_body(BASE .. "/search/")
  if not body then
    return nil
  end
  local want = norm(name)
  for _, m in ipairs(host.re2.find_all([[<option value="([^"]*)"[^>]*>([^<]*)</option>]], body)) do
    local slug = trim(m[2])
    if slug ~= "" then
      local label = clean(m[3]):gsub("%s*%(%d+%)%s*$", "")
      if norm(label) == want then
        return slug
      end
    end
  end
  return nil
end

-- ── search ──────────────────────────────────────────────────────────────────
local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  local tags = params.tags or params.genres or {}
  if type(tags) == "string" then
    local list = {}
    for name in tags:gmatch("[^,]+") do
      list[#list + 1] = trim(name)
    end
    tags = list
  end

  -- Query and genre are independent filters the site accepts together, so
  -- both are forwarded instead of one shadowing the other.
  local query = "?q=" .. host.url_encode(q)
  if type(tags) == "table" and #tags > 0 then
    local slug = genre_slug(tags[1])
    if slug then
      query = query .. "&genre=" .. host.url_encode(slug)
    end
  end
  if page > 1 then
    query = query .. "&page=" .. tostring(page)
  end

  local body, err = host.http.fetch_body(BASE .. "/search/" .. query)
  if not body then
    return { ok = false, error = err or "silentquill: search failed" }
  end

  local items = parse_cards(body)
  local total = result_total(body)
  if total == 0 then
    total = #items
  end
  local pages = math.max(1, math.ceil(total / PER_PAGE))
  return { ok = true, data = { items = items, total = total, pages = pages } }
end

-- ── detail ──────────────────────────────────────────────────────────────────
local function detail(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "silentquill: missing id" }
  end
  local body, err = host.http.fetch_body(BASE .. "/series/" .. slug .. "/")
  if not body then
    return { ok = false, error = err or "silentquill: detail failed" }
  end

  local tags, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(
    [[<a[^>]*href="/search/\?genre=[^"]*"[^>]*>([^<]+)</a>]], body)) do
    local name = clean(m[2])
    if name ~= "" and not seen[name] then
      seen[name] = true
      tags[#tags + 1] = name
    end
  end

  local status = "unknown"
  local raw_status = host.re2.capture([[Status</dt><dd[^>]*>([^<]+)</dd>]], body)
  if raw_status then
    status = host.text.normalize_status(trim(raw_status))
  end

  return {
    ok = true,
    data = {
      id = slug,
      name = clean(host.re2.capture([[<h1[^>]*>([^<]+)</h1>]], body) or ""),
      -- The cover sits in the zoom button; volume thumbnails share the same
      -- class but carry alt="Volume N", so the aria-label pins the right img.
      cover = BASE .. trim(host.re2.capture(
        [[(?s)aria-label="[^"]*view full size"[^>]*>\s*<img[^>]*src="([^"]+)"]], body) or ""),
      status = status,
      tags = tags,
      release_at = 0,
      description = clean(host.re2.capture([[<meta name="description" content="([^"]*)"]], body) or ""),
      authors = {},
      artists = {},
      url = BASE .. "/series/" .. slug .. "/",
    },
  }
end

-- ── chapters ────────────────────────────────────────────────────────────────
-- Rows are newest-first anchors whose label is "Ch. <!-- -->39" (React
-- comment between the word and the number) plus a relative date.
local ROW = [[(?s)<a class="grid h-11[^"]*"[^>]*href="/([^"/]+)/"[^>]*>(.*?)</a>]]

-- The site renders relative ages without the word "ago" ("3 months"), which
-- the host parser only accepts as "<n> <unit> ago".
local function rel_epoch(s)
  local label = trim(s)
  if label == "" then
    return 0
  end
  if not label:find("ago") and not label:find("%d%d%d%d%-") then
    label = label .. " ago"
  end
  return host.text.date_epoch(label) or 0
end

local function chapters(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = true, data = {} }
  end
  local body, err = host.http.fetch_body(BASE .. "/series/" .. slug .. "/")
  if not body then
    return { ok = false, error = err or "silentquill: chapters failed" }
  end

  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(ROW, body)) do
    local token = trim(m[2])
    local inner = m[3]
    -- Only this title's own chapter rows: the page also lists "Latest" rows
    -- for other series, which carry a different slug prefix.
    if token:sub(1, #slug + 1) == slug .. "-" and not seen[token] then
      local number = tonumber(host.re2.capture([[Ch\.[^0-9]*([0-9][0-9.]*)]], inner) or "")
      if number then
        seen[token] = true
        out[#out + 1] = {
          id = slug .. ":" .. token,
          number = number,
          title = "Chapter " .. tostring(number),
          release_at = rel_epoch(host.re2.capture([[text-right[^"]*">([^<]*)<]], inner) or ""),
          pages = 0,
        }
      end
    end
  end

  table.sort(out, function(a, b)
    return (a.number or 0) < (b.number or 0)
  end)
  return { ok = true, data = out }
end

-- ── pages ───────────────────────────────────────────────────────────────────
-- The reader ships no <img> tags: the page list lives in the RSC payload.
-- Page images are the only /img/p/ paths on a chapter page; every other
-- proxied image (covers, og:image) uses /img/<base64> or /img/og/.
local IMG = [[/img/p/([A-Za-z0-9._-]+)]]

local function pages(params)
  local composite = trim(params.id or "")
  local slug, token = composite:match("^([^:]+):(.+)$")
  if not slug or not token then
    return { ok = false, error = "silentquill: chapter id must be slug:token, got " .. composite }
  end
  local body, err = host.http.fetch_body(BASE .. "/" .. token .. "/")
  if not body then
    return { ok = false, error = err or "silentquill: pages failed" }
  end

  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(IMG, body)) do
    local path = trim(m[2])
    if path ~= "" and not seen[path] then
      seen[path] = true
      out[#out + 1] = BASE .. "/img/p/" .. path
    end
  end
  if #out == 0 then
    return { ok = false, error = "silentquill: chapter " .. token .. " has no pages yet" }
  end
  return { ok = true, data = out }
end

-- ── genres ──────────────────────────────────────────────────────────────────
-- The filter select is server-rendered with the live counts, so the list
-- never goes stale the way a hard-coded table would. The "All genres" option
-- (empty value) is not a genre.
local function genres()
  local body, err = host.http.fetch_body(BASE .. "/search/")
  if not body then
    return { ok = false, error = err or "silentquill: genres failed" }
  end
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[<option value="([^"]*)"[^>]*>([^<]*)</option>]], body)) do
    local slug = trim(m[2])
    if slug ~= "" then
      local name = clean(m[3]):gsub("%s*%(%d+%)%s*$", "")
      if name ~= "" and not seen[name] then
        seen[name] = true
        out[#out + 1] = name
      end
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
    return { ok = false, error = "silentquill: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
