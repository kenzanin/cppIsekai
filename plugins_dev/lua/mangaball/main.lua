-- mangaball.net: Next.js frontend over its own JSON API. The SSR pages carry
-- no rows at all (skeletons only), so every read goes to api.mangaball.net/api/v1.
--
-- Traps measured live (2026-12-11):
--  * The API answers 403 to a non-browser UA (empty, python-requests, wreq); the
--    manifest pins a Chrome UA. Referer is not needed.
--  * `limit` is honoured up to 100 on search-advanced (200 silently returns 100).
--  * chapter-listing is worse: limit>400 answers 403, and limit=300 is accepted
--    but silently caps raw rows at 1000 (262 groups instead of 300), which would
--    make a paging loop believe it was done. 200 pages cleanly (200 groups/page).
--  * chapter-listing paginates RELEASES, not chapters: `total` counts releases
--    while `grouped_data` (groupBy=chapter_number) is what the reader wants.
--  * `title_id` must be the 24-hex id; a slug returns an empty list.
--  * Genre filtering is `included_tags=<comma-separated tag IDS>` -- names and
--    slugs both return total=0. Ids come from /tag/get-grouped.
--  * Cover paths sometimes use backslashes ("<id>\cover_x.jpg"); normalize.
--  * detail.description is an ARRAY of strings, date_published is a bare year.
local BASE = "https://mangaball.net"
local API = "https://api.mangaball.net/api/v1"
local COVER_HOST = "https://bulbasaur.poke-black-and-white.net/covers/"
local SEARCH_LIMIT = 100 -- API cap on search-advanced
local CH_PAGE = 200      -- safe page size for chapter-listing (see traps)
local CH_MAX_PAGES = 60  -- ponytail: 12000 releases; raise if a title trips it

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function get_json(url)
  return host.http.get_json(url, { accept = "application/json" })
end

local function epoch(s)
  return host.text.date_epoch(tostring(s or "")) or 0
end

local function strip_html(s)
  return (host.text.strip_html(tostring(s or "")):gsub("%s+", " "))
end

-- os is not in the sandbox, so a bare year becomes unix seconds here
-- (days_from_civil, Hinnant) instead of os.time.
local function year_epoch(y)
  if not y or y < 1900 or y > 2200 then
    return 0
  end
  local m, d = 1, 1
  local yy = y - (m <= 2 and 1 or 0)
  local era = math.floor(yy / 400)
  local yoe = yy - era * 400
  local doy = math.floor((153 * (m + (m > 2 and -3 or 9)) + 2) / 5) + d - 1
  local doe = yoe * 365 + math.floor(yoe / 4) - math.floor(yoe / 100) + doy
  return (era * 146097 + doe - 719468) * 86400
end

-- Absolute when already absolute; otherwise join the cover CDN. The stored path
-- may carry "\" separators, so fold those to "/" before joining.
local function cover_url(img)
  if type(img) ~= "table" then
    return ""
  end
  local cover = img.cover
  local path = type(cover) == "table" and (cover.path or cover.name) or nil
  if path and path ~= "" then
    path = tostring(path):gsub("\\", "/")
    if path:match("^https?://") then
      return path
    end
    return COVER_HOST .. path
  end
  return tostring(img.cdn_mangadex or "")
end

local function names_of(list)
  local out, seen = {}, {}
  for _, v in ipairs(type(list) == "table" and list or {}) do
    if type(v) == "table" and v.name and not seen[v.name] then
      seen[v.name] = true
      out[#out + 1] = v.name
    end
  end
  return out
end

-- ── genres ─────────────────────────────────────────────────────────────────
-- /tag/get-grouped groups tags as format/genre/theme/content. Only the "genre"
-- group is the site's genre vocabulary; every entry carries the id the search
-- filter needs.
local GENRE_IDS, GENRE_NAMES

local function genre_table()
  if GENRE_IDS then
    return GENRE_IDS
  end
  local data, err = get_json(API .. "/tag/get-grouped")
  if err ~= nil then
    return nil, err
  end
  local groups = type(data) == "table" and data.data
  local genres = type(groups) == "table" and groups.genre
  local ids, names = {}, {}
  for _, t in ipairs(type(genres) == "table" and genres or {}) do
    if type(t) == "table" and t.id and t.name then
      ids[t.name:lower()] = t.id
      names[#names + 1] = t.name
    end
  end
  if #names == 0 then
    return nil, "mangaball: no genre list"
  end
  table.sort(names)
  GENRE_IDS, GENRE_NAMES = ids, names
  return ids
end

-- "Action,Fantasy" -> tag ids, in the order asked; unknown names are dropped.
local function tag_ids(raw)
  if type(raw) == "table" then
    raw = table.concat(raw, ",")
  end
  raw = tostring(raw or "")
  if raw == "" then
    return {}
  end
  local ids = genre_table()
  if not ids then
    return {}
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
local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  local limit = math.min(math.max(1, tonumber(params.limit) or 24), SEARCH_LIMIT)
  local ids = tag_ids(params.tags or params.genres)
  local url = API .. "/title/search-advanced?page=" .. page .. "&limit=" .. limit
  if q ~= "" then
    url = url .. "&keyword=" .. host.url_encode(q)
  end
  if #ids > 0 then
    url = url .. "&included_tags=" .. host.url_encode(table.concat(ids, ","))
  end
  local data, err = get_json(url)
  if err ~= nil then
    return { ok = false, error = err }
  end
  local rows = type(data) == "table" and data.data or {}
  local items = {}
  for _, r in ipairs(type(rows) == "table" and rows or {}) do
    if type(r) == "table" and r.id then
      items[#items + 1] = {
        id = r.id,
        name = r.name or "",
        cover = cover_url(r.image),
        status = host.text.normalize_status(r.status),
      }
    end
  end
  local pg = type(data) == "table" and data.pagination or {}
  local total = tonumber(pg.total)
  local pages = tonumber(pg.total_pages)
  return { ok = true, data = { items = items, total = total, pages = pages } }
end

-- ── detail ─────────────────────────────────────────────────────────────────
local function detail(params)
  local id = trim(params.id or "")
  if id == "" then
    return { ok = false, error = "mangaball: missing id" }
  end
  -- Accepts the hex id, the slug, or "<hex>-<slug>" (the site's canonical URL).
  local data, err = get_json(API .. "/title/detail/" .. host.url_encode(id))
  if err ~= nil then
    return { ok = false, error = err }
  end
  local d = type(data) == "table" and data.data
  if type(d) ~= "table" then
    return { ok = false, error = "mangaball: no title for " .. id }
  end
  local tags = {}
  for _, t in ipairs(type(d.tags) == "table" and d.tags or {}) do
    if type(t) == "table" and t.name then
      tags[#tags + 1] = t.name
    end
  end
  local desc = d.description
  if type(desc) == "table" then
    desc = table.concat(desc, "\n")
  end
  local year = tonumber(d.date_published)
  return {
    ok = true,
    data = {
      id = d.id or id,
      name = d.name or "",
      cover = cover_url(d.image),
      status = host.text.normalize_status(d.status),
      tags = tags,
      authors = names_of(d.author or d.authors),
      -- roles are always null upstream and `author` == `authors`, so the two
      -- cannot be split; artists stays empty instead of echoing authors.
      artists = {},
      description = strip_html(desc),
      -- date_published is a bare year; the host wants unix seconds.
      release_at = year_epoch(year),
      url = BASE .. "/title-detail/" .. tostring(d.id or id) .. "-" .. tostring(d.slug or ""),
    },
  }
end

-- ── chapters ───────────────────────────────────────────────────────────────
local function chapters(params)
  local id = trim(params.id or "")
  if id == "" then
    return { ok = false, error = "mangaball: missing id" }
  end
  local lang = trim(params.lang or "en")
  local out, seen = {}, {}
  local page, total_pages = 1, 1
  repeat
    local url = API
      .. "/title/chapter-listing?title_id="
      .. host.url_encode(id)
      .. "&page="
      .. page
      .. "&limit="
      .. CH_PAGE
      .. "&sortOrder=asc&groupBy=chapter_number&lang="
      .. host.url_encode(lang)
    local data, err = get_json(url)
    if err ~= nil then
      return { ok = false, error = err }
    end
    local groups = type(data) == "table" and data.grouped_data or {}
    for _, g in ipairs(type(groups) == "table" and groups or {}) do
      local num = tonumber(g.chapter_number)
      local rel = type(g.releases) == "table" and g.releases[1] or nil
      if num and type(rel) == "table" and rel.id and not seen[num] then
        seen[num] = true
        out[#out + 1] = {
          id = rel.id,
          number = num,
          title = g.title or rel.name or ("Chapter " .. tostring(num)),
          release_at = epoch(rel.created_at),
        }
      end
    end
    local pg = type(data) == "table" and data.pagination or {}
    total_pages = tonumber(pg.total_pages) or 1
    page = page + 1
  until page > total_pages or page > CH_MAX_PAGES
  if #out == 0 then
    return { ok = false, error = "mangaball: no chapters for " .. id }
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

-- ── pages ──────────────────────────────────────────────────────────────────
-- The chapter id IS the release id; one request returns every page URL.
local function pages(params)
  local id = trim(params.id or "")
  if id == "" then
    return { ok = false, error = "mangaball: missing chapter id" }
  end
  local data, err = get_json(API .. "/chapter-detail?chapter_id=" .. host.url_encode(id))
  if err ~= nil then
    return { ok = false, error = err }
  end
  local ch = type(data) == "table" and type(data.data) == "table" and data.data.chapter
  local list = type(ch) == "table" and ch.pages
  local out = {}
  for _, u in ipairs(type(list) == "table" and list or {}) do
    if type(u) == "string" and u ~= "" then
      out[#out + 1] = u
    end
  end
  if #out == 0 then
    return { ok = false, error = "mangaball: no pages for " .. id }
  end
  return { ok = true, data = out }
end

local methods = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = methods[req.method]
  if fn then
    return fn(req.params or {})
  end
  if req.method == "genres" then
    local _ = genre_table()
    if not GENRE_NAMES then
      return { ok = false, error = "mangaball: genre vocabulary unavailable" }
    end
    return { ok = true, data = GENRE_NAMES }
  end
  return { ok = false, error = "mangaball: unknown method " .. tostring(req.method) }
end
