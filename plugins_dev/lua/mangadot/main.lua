-- MANGADOT (mangadot.net). Public JSON API behind the SPA; no Cloudflare on
-- /api/*. Envelope { ok, data | error }.
local host_url = "https://mangadot.net"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"

local function get_json(url)
  local ok, body = pcall(host.http.fetch_body, url, { timeout_ms = 30000, user_agent = UA })
  if not ok or type(body) ~= "string" or #body == 0 then
    return nil, "fetch failed"
  end
  local okj, doc = pcall(json.decode, body)
  if not okj or type(doc) ~= "table" then
    return nil, "invalid JSON body"
  end
  return doc
end

-- authors/artists arrive as JSON-encoded strings (e.g. "[\"Glumph\"]").
local function names_of(raw)
  if type(raw) == "table" then
    return raw
  end
  if type(raw) ~= "string" or raw == "" then
    return {}
  end
  local ok, arr = pcall(json.decode, raw)
  if ok and type(arr) == "table" then
    return arr
  end
  return {}
end

local function abs(u)
  return host.url_abs(host_url, tostring(u or ""))
end

-- "Ongoing"/"Completed"/... -> canonical status.
local function norm(s)
  return host.text.normalize_status(tostring(s or ""))
end

-- First non-empty id-like param: JSON integers decode as floats
-- (1318 -> tostring "1318.0"), so numbers format as integer strings.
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

local function manga_item(m)
  local id = id_of(m.id)
  return {
    id = id,
    slug = id,
    name = host.text.strip_html(tostring(m.title or id)),
    cover = abs(m.photo),
    url = host_url .. "/manga/" .. id,
    status = norm(m.status),
  }
end

-- genre chips accept the facet key names verbatim; search joins them with
-- commas into the genres= filter.
local function genre_param(p)
  local raw = p.genres or p.tags or ""
  if type(raw) == "table" then
    return table.concat(raw, ",")
  end
  return tostring(raw)
end

-- page/limit pass through: the site's API is offset-paged (page N + limit),
-- and total comes from pagination.total_results, not #items -- the UI pager
-- divides total by its own page size, so the site's total_pages (at a
-- different page size) is never echoed back.
local search = function(p)
  local q = host.url_encode(tostring(p.q or p.query or p.title or p.name or ""))
  local page = math.max(1, tonumber(p.page) or 1)
  local parts = { "search=" .. q, "limit=" .. string.format("%d", tonumber(p.limit) or 28),
                  "page=" .. string.format("%d", page) }
  local g = genre_param(p)
  if g ~= "" then
    parts[#parts + 1] = "genres=" .. host.url_encode(g)
  end
  local doc, err = get_json(host_url .. "/api/search?" .. table.concat(parts, "&"))
  if not doc then
    return { ok = false, error = err }
  end
  local items = {}
  for _, m in ipairs(doc.manga_list or {}) do
    if type(m) == "table" and m.id then
      items[#items + 1] = manga_item(m)
    end
  end
  local pg = type(doc) == "table" and doc.pagination or {}
  return { ok = true, data = { items = items, total = tonumber(pg.total_results) or #items } }
end

local detail = function(p)
  local id = id_of(p.id, p.slug)
  if id == "" then
    return { ok = false, error = "mangadot: missing id" }
  end
  local doc, err = get_json(host_url .. "/api/manga/" .. id)
  if not doc then
    return { ok = false, error = err }
  end
  local m = doc.manga or {}
  local tags = {}
  for _, t in ipairs(m.genres or {}) do
    tags[#tags + 1] = tostring(t)
  end
  return {
    ok = true,
    data = {
      name = host.text.strip_html(tostring(m.title or id)),
      description = tostring(m.description or ""),
      cover = abs(m.photo),
      status = norm(m.status),
      tags = tags,
      authors = names_of(m.authors),
      artists = names_of(m.artists),
      release_at = tonumber(host.text.date_epoch(tostring(m.date_added or ""))) or 0,
      url = host_url .. "/manga/" .. id,
    },
  }
end

-- chapters/list returns one row per group upload; collapse duplicates by
-- chapter_number, keeping the first row seen (API orders newest first).
local chapters = function(p)
  local id = id_of(p.id, p.slug)
  if id == "" then
    return { ok = false, error = "mangadot: missing id" }
  end
  local doc, err = get_json(host_url .. "/api/manga/" .. id .. "/chapters/list")
  if not doc then
    return { ok = false, error = err }
  end
  local out, seen = {}, {}
  for _, c in ipairs(doc) do
    if type(c) == "table" and c.id then
      local num = tonumber(c.chapter_number) or 0
      local key = tostring(c.chapter_number)
      if not seen[key] then
        seen[key] = true
        local title = tostring(c.chapter_title or "")
        if title == "" then
          title = "Chapter " .. string.format("%g", num)
        end
        out[#out + 1] = {
          id = id_of(c.id),
          number = num,
          title = title,
          release_at = tonumber(host.text.date_epoch(tostring(c.date_added or ""))) or 0,
          url = host_url .. "/manga/" .. id .. "?chapter=" .. id_of(c.id),
        }
      end
    end
  end
  table.sort(out, function(a, b)
    return a.number < b.number
  end)
  return { ok = true, data = out }
end

local pages = function(p)
  local cid = id_of(p.id, p.ch_id, p.chapter)
  if cid == "" then
    return { ok = false, error = "mangadot: missing chapter id" }
  end
  local doc, err = get_json(host_url .. "/api/uploads/" .. cid .. "/images")
  if not doc then
    return { ok = false, error = err }
  end
  local out = {}
  for _, img in ipairs(doc.images or {}) do
    if type(img) == "table" and img.url then
      out[#out + 1] = abs(img.url)
    end
  end
  return { ok = true, data = out }
end

-- The genre list is the site's own facet counts (search?facets=1).
local genres = function(_)
  local doc, err = get_json(host_url .. "/api/search?facets=1&limit=1")
  if not doc then
    return { ok = false, error = err }
  end
  local out = {}
  for _, f in ipairs((doc.facets or {}).genres or {}) do
    if type(f) == "table" and f.key then
      out[#out + 1] = tostring(f.key)
    end
  end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages, genres = genres }

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "mangadot: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
