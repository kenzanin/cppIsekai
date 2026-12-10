-- mangataro.org: custom Tailwind theme (WordPress back-end), HTML + JSON APIs.
-- Port of goIsekai examples/plugins/lua/mangataro to the cppIsekai host ABI.
-- Search/detail are SSR; chapters need a client-side token
--   md5(ts .. "mng_ch_" .. YYYYMMDDHHUTC)[:16]
-- reproduced host-side (host.now + date_to_iso, UTC); pages are a plain JSON
-- list on /auth/chapter-content. Page images (mangataro.yachts) serve 200
-- with or without Referer -- no special-case.
local BASE = "https://mangataro.org"

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

local function first(t)
  return type(t) == "table" and t[1] or nil
end

-- ── search ─────────────────────────────────────────────────────────────────
-- Result card: <a href=".../manga/<slug>"><img src=cover alt=Title ...>.
local CARD = [[<a href="[^"]*/manga/([a-z0-9%-]+)/?"[^>]*>\s*<img[^>]*?src="([^"]+)"[^>]*?alt="([^"]+)"]]

local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local url = BASE .. "/?s=" .. host.url_encode(q)
  local body, err = host.http.fetch_body(url)
  if not body then
    return { ok = false, error = err or "mangataro: search failed" }
  end
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(CARD, body)) do
    local slug, cover, title = m[2], m[3], m[4]
    if slug and slug ~= "" and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = {
        id = slug,
        name = clean(title),
        cover = trim(cover),
        url = BASE .. "/manga/" .. slug,
      }
    end
  end
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end

-- ── detail ─────────────────────────────────────────────────────────────────
local function detail(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "mangataro: missing id" }
  end
  local body, err = host.http.fetch_body(BASE .. "/manga/" .. slug)
  if not body then
    return { ok = false, error = err or "mangataro: detail failed" }
  end

  local tags, seen = {}, {}
  for _, t in ipairs(host.html.select(body, "a[href*='/tag/']")) do
    t = clean(t)
    if t ~= "" and not seen[t] then
      seen[t] = true
      tags[#tags + 1] = t
    end
  end
  -- credits row: "<div>Go, Yeong-Hun, Pop</div><div...>Author & Artist</div>"
  local authors_raw = host.re2.capture([[<div[^>]*>([^<]+)</div>\s*<div[^>]*>Author]]  , body) or ""
  local authors = {}
  for name in (clean(authors_raw) .. ","):gmatch("%s*(.-)%s*,") do
    if name ~= "" then
      authors[#authors + 1] = name
    end
  end

  return {
    ok = true,
    data = {
      id = slug,
      -- two h1s (site + manga); the manga one carries line-clamp-2
      name = clean(first(host.html.select(body, "h1.line-clamp-2")) or slug),
      cover = trim(first(host.html.attr(body, "meta[property='og:image']", "content")) or ""),
      status = host.text.normalize_status(first(host.html.attr(body, "[data-status]", "data-status")) or ""),
      tags = tags,
      release_at = 0,
      description = host.text.clean(first(host.html.select(body, "#description-content-tab")) or ""),
      authors = authors,
      artists = {}, -- one combined "Author & Artist" row
      url = BASE .. "/manga/" .. slug,
    },
  }
end

-- ── chapters ───────────────────────────────────────────────────────────────
-- GET /auth/manga-chapters?manga_id=N&_t=token&_ts=ts; token =
-- md5(ts .. "mng_ch_" .. YYYYMMDDHHUTC)[:16], the site's generateToken().
local function chapter_token(ts)
  local ymd = host.text.date_to_iso(tostring(ts))
  if not ymd then
    return nil
  end
  -- date_to_iso is date-only; the UTC hour comes off the epoch directly.
  local hh = string.format("%02d", math.floor((ts % 86400) / 3600))
  return host.crypto.md5_hex(tostring(ts) .. "mng_ch_" .. ymd:gsub("%D", "") .. hh):sub(1, 16)
end

local function chapters(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "mangataro: missing id" }
  end
  local detail_body, err = host.http.fetch_body(BASE .. "/manga/" .. slug)
  if not detail_body then
    return { ok = false, error = err or "mangataro: chapters failed" }
  end
  local manga_id = first(host.html.attr(detail_body, "[data-manga-id]", "data-manga-id"))
  if not manga_id or manga_id == "" then
    return { ok = false, error = "mangataro: no manga id on " .. slug }
  end
  local ts = host.now()
  local token = chapter_token(ts)
  local body, err2 = host.http.fetch_body(
    BASE .. "/auth/manga-chapters?manga_id=" .. manga_id .. "&_t=" .. token .. "&_ts=" .. tostring(ts),
    { headers = { Referer = BASE .. "/manga/" .. slug } }
  )
  if not body then
    return { ok = false, error = err2 or "mangataro: chapters api failed" }
  end
  local ok, data = pcall(json.decode, body)
  local list = ok and type(data) == "table" and type(data.chapters) == "table" and data.chapters or nil
  if not list then
    return { ok = false, error = "mangataro: bad chapters payload" }
  end
  local out = {}
  for _, ch in ipairs(list) do
    out[#out + 1] = {
      id = tostring(ch.id or ""),
      number = host.text.chapter_num(tostring(ch.chapter or "")) or 0,
      title = clean(ch.title or ""),
      -- "8 months ago" -- relative layouts are host text-domain
      release_at = host.text.date_epoch(tostring(ch.date or "")) or 0,
    }
  end
  if #out == 0 then
    return { ok = false, error = "mangataro: no chapters for " .. slug }
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

-- ── pages ──────────────────────────────────────────────────────────────────
local function pages(params)
  local id = trim(params.id or "")
  local num = id:match("(%d+)%s*$")
  if not num then
    return { ok = false, error = "mangataro: no chapter number in " .. id }
  end
  local body, err = host.http.fetch_body(BASE .. "/auth/chapter-content?chapter_id=" .. num)
  if not body then
    return { ok = false, error = err or "mangataro: pages failed" }
  end
  local ok, data = pcall(json.decode, body)
  local images = ok and type(data) == "table" and type(data.images) == "table" and data.images or nil
  if not images or #images == 0 then
    return { ok = false, error = "mangataro: no pages for " .. id }
  end
  local out = {}
  for _, u in ipairs(images) do
    out[#out + 1] = tostring(u)
  end
  return { ok = true, data = out }
end

-- Tag vocabulary harvested from detail-page chips (live 2026-11-28, all
-- /tag/<slug> pages 200); filter keys off these slugs.
local GENRES = {
  { "action", "Action" },
  { "adaptation", "Adaptation" },
  { "adventure", "Adventure" },
  { "award-winning", "Award Winning" },
  { "ecchi", "Ecchi" },
  { "isekai", "Isekai" },
  { "martial-arts", "Martial Arts" },
  { "mecha", "Mecha" },
  { "mythology", "Mythology" },
  { "reincarnation", "Reincarnation" },
  { "romance", "Romance" },
  { "shounen", "Shounen" },
  { "slice-of-life", "Slice of Life" },
  { "team-sports", "Team Sports" },
  { "video-game", "Video Game" },
}

local methods = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = methods[req.method]
  if fn == nil then
    if req.method == "genres" then
      local names = {}
      for _, g in ipairs(GENRES) do
        names[#names + 1] = g[2]
      end
      return { ok = true, data = names }
    end
    return { ok = false, error = "unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
