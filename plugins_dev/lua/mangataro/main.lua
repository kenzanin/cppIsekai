-- mangataro.org: WordPress + Tailwind SSR for search/detail, JSON for the rest.
-- search/detail are server-rendered HTML; browse/filter is the site's own
-- POST /wp-json/manga/v1/load (24 rows per page, no total, no limit param).
-- Chapters need a client-side token:
--   md5(ts .. "mng_ch_" .. YYYYMMDDHHUTC)[:16]   (the site's generateToken())
-- reproduced host-side from host.now() + UTC hour off the epoch.
-- Pages are a plain JSON list on /auth/chapter-content?chapter_id=<id>.
-- Page images (mangataro.yachts) serve 200 with or without Referer.
local BASE = "https://mangataro.org"
local SITE_PAGE = 24 -- /wp-json/manga/v1/load rows per page; it ignores `limit`

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

local function first(t)
  return type(t) == "table" and t[1] or nil
end

local function slug_of(url)
  return tostring(url or ""):match("/manga/([^/?#]+)")
end

-- ── browse API ─────────────────────────────────────────────────────────────
-- POST JSON; returns the row array or nil, err.
local function load_page(site_page, q, genre_ids)
  local genres = "[]"
  if genre_ids and #genre_ids > 0 then
    genres = "[" .. table.concat(genre_ids, ",") .. "]"
  end
  local payload = json.encode({
    page = site_page,
    search = q,
    years = "[]",
    genres = genres,
    types = "[]",
    statuses = "[]",
    sort = "post_desc",
    genreMatchMode = "any",
  })
  local res, err = host.http.fetch(BASE .. "/wp-json/manga/v1/load", {
    method = "POST",
    body = payload,
    headers = { ["Content-Type"] = "application/json" },
    accept = "application/json",
  })
  if err ~= nil then
    return nil, err
  end
  if res.status ~= 200 then
    return nil, "mangataro: browse status " .. tostring(res.status)
  end
  local ok, rows = pcall(json.decode, res.body)
  if not ok or type(rows) ~= "table" then
    return nil, "mangataro: bad browse payload"
  end
  return rows
end

-- ── genre vocabulary ───────────────────────────────────────────────────────
-- The /browse filter chips carry data-value="<id>" + label; ids < 2000 are the
-- site's canonical taxonomy (2xxx/4xxx/7xxx are user tags, often junk).
local function parse_genre_chips(body)
  local ids, names = {}, {}
  for _, m in ipairs(host.re2.find_all(
    [[data-value="(\d+)"><div class="flex items-center gap-2">\s*<span[^>]*></span>\s*([^<]+)</div>]], body)) do
    local id, label = m[2], clean(m[3]) -- find_all: m[1] is the whole match
    if label ~= "" and tonumber(id) < 2000 then
      ids[label:lower()] = id
      names[#names + 1] = label
    end
  end
  return ids, names
end

-- Memoised for the life of the runtime: one 280KB page, then lookups are free.
local GENRE_IDS, GENRE_NAMES

local function genre_table()
  if GENRE_IDS then
    return GENRE_IDS
  end
  local body, err = host.http.fetch_body(BASE .. "/browse")
  if not body then
    return nil, err or "mangataro: browse failed"
  end
  local ids, names = parse_genre_chips(body)
  if #names == 0 then
    return nil, "mangataro: no genre chips"
  end
  GENRE_IDS, GENRE_NAMES = ids, names
  return ids
end

-- "Action,Fantasy" (or a table) -> site genre ids, in the order asked.
local function genre_ids(raw)
  if type(raw) == "table" then
    raw = table.concat(raw, ",")
  end
  raw = tostring(raw or "")
  if raw == "" then
    return {}
  end
  local ids = genre_table()
  if not ids then
    return nil
  end
  local out = {}
  for name in raw:gmatch("[^,]+") do
    local id = ids[trim(name):lower()]
    if id then
      out[#out + 1] = id
    end
  end
  return out
end

-- ── search ─────────────────────────────────────────────────────────────────
-- The host asks for a (page, limit) window; the site only pages by 24, so
-- fetch just the site pages covering the window (one, or two when it
-- straddles) and slice. The site publishes no total anywhere (the SSR /?s=
-- page has no count either), so total is a lower bound: offset + shown, plus
-- one more limit-sized step while the last site page came back full.
-- ponytail: lower-bound total; upgrade if the site grows a count endpoint.
-- window_plan maps the host window onto the site's fixed 24-row pages.
local function window_plan(page, limit)
  local offset = (page - 1) * limit
  local site_page = math.floor(offset / SITE_PAGE) + 1
  return offset, site_page, offset - (site_page - 1) * SITE_PAGE
end

local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  local limit = math.max(1, tonumber(params.limit) or SITE_PAGE)
  local gids = genre_ids(params.tags or params.genres)
  if gids == nil then
    return { ok = false, error = "mangataro: genre vocabulary unavailable" }
  end

  local offset, site_page, start = window_plan(page, limit)
  local rows, more = {}, true
  while #rows < start + limit do
    local batch, err = load_page(site_page, q, gids)
    if not batch then
      return { ok = false, error = err }
    end
    for i = 1, #batch do
      rows[#rows + 1] = batch[i]
    end
    if #batch < SITE_PAGE then
      more = false
      break
    end
    site_page = site_page + 1
  end

  local items, seen = {}, {}
  for i = start + 1, math.min(#rows, start + limit) do
    local r = rows[i]
    local slug = slug_of(r.url)
    if type(r) == "table" and slug and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = {
        id = slug,
        name = clean(r.title),
        cover = trim(r.cover),
        status = host.text.normalize_status(tostring(r.status or "")),
        url = BASE .. "/manga/" .. slug,
      }
    end
  end
  -- The site publishes no total: offset + shown, plus one limit-sized step
  -- while the last site page came back full. That lower bound self-corrects
  -- on the real last page, so a pager never walks past the end.
  return { ok = true, data = { items = items, total = offset + #items + (more and limit or 0) } }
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
  -- credits row: "<div>Go, Yeong-Hun, Pop</div><div ...>Author & Artist</div>"
  local authors_raw = host.re2.capture(
    [[<div class="text-sm text-neutral-200">([^<]+)</div><div class="text-xs text-neutral-400 text-left">Author]], body) or ""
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
      -- two h1s (site chrome + manga); the manga one carries line-clamp-2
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
    return { ok = false, error = "mangataro: no chapter id in " .. id }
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

local methods = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = methods[req.method]
  if fn == nil then
    if req.method == "genres" then
      local names = genre_table()
      if not names then
        return { ok = false, error = "mangataro: genre vocabulary unavailable" }
      end
      return { ok = true, data = GENRE_NAMES }
    end
    if req.method == "slug_of" then
      return { ok = true, data = { slug = slug_of(req.params and req.params.url or "") } }
    end
    if req.method == "genre_ids" then
      local p = req.params or {}
      local ids, names = parse_genre_chips(tostring(p.html or ""))
      local out = {}
      for name in tostring(p.tags or ""):gmatch("[^,]+") do
        local id = ids[trim(name):lower()]
        if id then
          out[#out + 1] = id
        end
      end
      return { ok = true, data = { ids = out, names = names } }
    end
    if req.method == "window_plan" then
      local p = req.params or {}
      local offset, site_page, start = window_plan(tonumber(p.page) or 1, tonumber(p.limit) or SITE_PAGE)
      return { ok = true, data = { offset = offset, site_page = site_page, start = start } }
    end
    return { ok = false, error = "unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
