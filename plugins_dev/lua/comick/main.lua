-- ComicK (comick.art): Laravel JSON API behind an Alpine SPA. No Cloudflare
-- on /api/* or /comic/* (verified plain curl), so no browser fallback.
-- Envelope { ok, data | error }.
local SITE = "https://comick.art"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local MAXHOP = 20 -- ponytail: cursor-walk cap for one search window

local function fetch(url)
  local ok, body = pcall(host.http.fetch_body, url, { timeout_ms = 30000, user_agent = UA })
  if not ok or type(body) ~= "string" or #body == 0 then
    return nil, "fetch failed"
  end
  return body
end

local function get_json(url)
  local body, err = fetch(url)
  if not body then
    return nil, err
  end
  local okj, doc = pcall(json.decode, body)
  if not okj or type(doc) ~= "table" then
    return nil, "invalid JSON body"
  end
  return doc
end

local function strip(s)
  return host.text.strip_html(tostring(s or ""))
end

-- The API status is an int, not a word: 1 ongoing, 2 completed, 3 hiatus,
-- 4 cancelled (the SPA's getComicStatus). host.text.normalize_status maps the
-- words to the canonical vocabulary.
local STATUS = { [1] = "Ongoing", [2] = "Completed", [3] = "Hiatus", [4] = "Cancelled" }

local function status_of(v)
  local n = tonumber(v)
  if n == nil then
    return host.text.normalize_status(tostring(v or ""))
  end
  -- unmapped int: no site vocabulary to normalize, so it is simply unknown
  return host.text.normalize_status(STATUS[n] or "")
end

-- First non-empty id-like param: JSON integers decode as floats
-- (5951 -> "5951.0"), so numbers format as integer strings.
local function id_of(...)
  for _, v in ipairs({ ... }) do
    if type(v) == "number" then
      return string.format("%d", v)
    end
    if type(v) == "string" and v ~= "" then
      return v
    end
  end
  return ""
end

local function genre_names(m)
  local out = {}
  for _, g in ipairs(m.md_comic_md_genres or {}) do
    local name = type(g) == "table" and g.md_genres and g.md_genres.name
    if name then
      out[#out + 1] = tostring(name)
    end
  end
  return out
end

local function manga_item(m)
  local slug = tostring(m.slug or id_of(m.id))
  return {
    id = slug,
    slug = slug,
    name = strip(m.title),
    cover = tostring(m.default_thumbnail or ""),
    url = SITE .. "/comic/" .. slug,
    status = status_of(m.status),
  }
end

-- The API is cursor-paged and ignores limit/page: every call answers 50 rows
-- plus next_cursor (no grand total). The plugin walks cursors until the
-- requested (page-1)*limit+limit window is covered, then slices locally.
local function search(p)
  local q = tostring(p.q or p.query or p.title or p.name or "")
  local page = math.max(1, tonumber(p.page) or 1)
  local limit = math.max(1, tonumber(p.limit) or 12)
  local want = page * limit
  local base = SITE .. "/api/search?type=comic&q=" .. host.url_encode(q)
  local url, rows, cursor = base, {}, nil
  for _ = 1, MAXHOP do
    local doc, err = get_json(url)
    if not doc then
      if #rows == 0 then
        return { ok = false, error = err }
      end
      break
    end
    for _, m in ipairs(doc.data or {}) do
      if type(m) == "table" and (m.slug or m.id) then
        rows[#rows + 1] = manga_item(m)
      end
    end
    cursor = doc.next_cursor
    if not cursor or #rows >= want then
      break
    end
    url = base .. "&cursor=" .. host.url_encode(tostring(cursor))
  end
  local start = (page - 1) * limit + 1
  local items = {}
  for i = start, math.min(start + limit - 1, #rows) do
    items[#items + 1] = rows[i]
  end
  return {
    ok = true,
    data = {
      items = items,
      total = #rows,
      pages = cursor and (page + 1) or page, -- cursor left = more behind it
    },
  }
end

-- The SSR page embeds the whole title record in <script id="comic-data">; the
-- API has no per-comic route (api/comics/<slug> is 404), so parse the blob.
local function comic_data(slug)
  local body, err = fetch(SITE .. "/comic/" .. host.url_encode(slug))
  if not body then
    return nil, err
  end
  local i = body:find('id="comic-data"', 1, true)
  if not i then
    return nil, "comic-data blob missing"
  end
  local from = body:find(">", i, true)
  local to = from and body:find("</script>", from, true)
  if not (from and to) then
    return nil, "comic-data blob malformed"
  end
  local okj, doc = pcall(json.decode, body:sub(from + 1, to - 1))
  if not okj or type(doc) ~= "table" then
    return nil, "comic-data not JSON"
  end
  return doc
end

local function detail(p)
  local slug = id_of(p.id, p.slug)
  if slug == "" then
    return { ok = false, error = "comick: missing id" }
  end
  local d, err = comic_data(slug)
  if not d then
    return { ok = false, error = err }
  end
  local authors, artists = {}, {}
  for _, a in ipairs(d.authors or {}) do
    if type(a) == "table" and a.name then
      authors[#authors + 1] = tostring(a.name)
    end
  end
  for _, a in ipairs(d.artists or {}) do
    if type(a) == "table" and a.name then
      artists[#artists + 1] = tostring(a.name)
    end
  end
  return {
    ok = true,
    data = {
      id = slug,
      name = strip(d.title),
      description = strip(d.desc),
      cover = tostring(d.default_thumbnail or ""),
      status = status_of(d.status),
      tags = genre_names(d),
      authors = authors,
      artists = artists,
      release_at = tonumber(host.text.date_epoch(tostring(d.year or ""))) or 0,
      url = SITE .. "/comic/" .. slug,
    },
  }
end

-- chapter-list is 60 rows per page, one row per scanlation-group upload, so
-- duplicates by chapter number are collapsed (chapOrder=asc keeps the first
-- row per number). The reader route passes a chapter id back verbatim to
-- pages, so the id is the full release key the API route needs:
-- <slug>/<hid>-chapter-<chap>-<lang> (the bare <hid>-chapter-<chap> is 404).
local function chapters(p)
  local slug = id_of(p.id, p.slug)
  if slug == "" then
    return { ok = false, error = "comick: missing id" }
  end
  local lang = tostring(p.lang or "en")
  local out, seen = {}, {}
  for page = 1, 200 do -- ponytail: page cap; real titles stop at last_page
    local url = SITE .. "/api/comics/" .. host.url_encode(slug) .. "/chapter-list?lang=" .. host.url_encode(lang)
      .. "&chapOrder=asc&page=" .. string.format("%d", page)
    local doc, err = get_json(url)
    if not doc then
      if page == 1 then
        return { ok = false, error = err }
      end
      break
    end
    for _, c in ipairs(doc.data or {}) do
      local chap = c.chap
      if type(c) == "table" and chap ~= nil and c.hid and not seen[tostring(chap)] then
        seen[tostring(chap)] = true
        local num = tonumber(chap) or 0
        local title = strip(c.title)
        if title == "" then
          title = "Chapter " .. string.format("%g", num)
        end
        out[#out + 1] = {
          id = slug .. "/" .. tostring(c.hid) .. "-chapter-" .. tostring(chap) .. "-" .. tostring(c.lang or lang),
          number = num,
          title = title,
          release_at = tonumber(host.text.date_epoch(tostring(c.created_at or ""))) or 0,
          pages = 0,
        }
      end
    end
    local pg = type(doc.pagination) == "table" and doc.pagination or {}
    if (tonumber(pg.current_page) or page) >= (tonumber(pg.last_page) or page) then
      break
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

-- One chapter id = one release: /api/comics/<chapter-id> answers the image
-- list in reading order. The CDN hotlink-checks (403 without a Referer); the
-- manifest image_referer covers /cache/img.
local function pages(p)
  local cid = id_of(p.id, p.ch_id, p.chapter)
  if cid == "" then
    return { ok = false, error = "comick: missing chapter id" }
  end
  local doc, err = get_json(SITE .. "/api/comics/" .. cid)
  if not doc then
    return { ok = false, error = err }
  end
  local out = {}
  for _, img in ipairs((doc.chapter or {}).images or {}) do
    if type(img) == "table" and img.url then
      out[#out + 1] = tostring(img.url)
    end
  end
  if #out == 0 then
    return { ok = false, error = "comick: no pages found" }
  end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "comick: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
