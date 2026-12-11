-- MonochromeCMS theme engine: pure JSON API, no HTML scraping at all.
--
-- Site shape (verified live 2026-12-11): the web UI is a thin client over
-- {api}/manga. Manifest params: site_url (for page urls/referer) and api_url.
--
-- Endpoints:
--   GET {api}/manga?limit=10&offset=N&title=<q>  -> {offset,limit,results[],total}
--   GET {api}/manga/<mangaId>                   -> one manga object
--   GET {api}/manga/<mangaId>/chapters          -> [{name,volume,number,scanGroup,
--                                                   id,version,length,uploadTime}]
--
-- Page urls are DERIVED, never fetched: {api}/media/<mangaId>/<chapterId>/<n>.jpg
-- ?version=<chapterVersion> for n in 1..length. The Kotlin lib derives them from
-- the manga id alone and 404s (verified: /media/<mangaId>/1.jpg -> 404); the
-- chapter id and version are part of the path.
--
-- Chapter id carries everything pages() needs, '~'-joined (the id crosses the
-- host as a title key, so no '/'):
--   <mangaId>~<chapterId>~<version>~<length>
local SITE = host.plugin.param("site_url") or "https://manga.d34d.one"
local API = host.plugin.param("api_url") or "https://api.manga.d34d.one"
local PAGE_SIZE = 10 -- the API's own page size; the host window maps onto it
local OPTS = { timeout_ms = 30000 }

local function get_json(u)
  local doc, err = host.http.get_json(u, OPTS)
  if type(doc) ~= "table" then
    return nil, "monochrome: bad json " .. tostring(err)
  end
  return doc
end

local function clean(s)
  return host.text.clean(tostring(s or ""))
end

-- "12.0" -> "12", "12.5" -> "12.5" (JSON decode hands integral numbers back as
-- floats, and the title must not read "Chapter 12.0").
local function numstr(n)
  if type(n) == "number" and n % 1 == 0 then
    return string.format("%d", n)
  end
  return tostring(n)
end

local function cover_of(m)
  if type(m) ~= "table" or m.id == nil then
    return ""
  end
  local v = m.version
  if v == nil then
    return API .. "/media/" .. tostring(m.id) .. "/cover.jpg"
  end
  return API .. "/media/" .. tostring(m.id) .. "/cover.jpg?version=" .. numstr(v)
end

local function item_of(m)
  return { id = tostring(m.id or ""), name = clean(m.title), cover = cover_of(m) }
end

local methods = {}

methods.search = function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local offset = (page - 1) * PAGE_SIZE
  local doc, err = get_json(API .. "/manga?limit=" .. PAGE_SIZE .. "&offset=" .. offset
    .. "&title=" .. host.url_encode(q))
  if not doc then
    return { ok = false, error = err }
  end
  local items = {}
  for _, m in ipairs(doc.results or {}) do
    items[#items + 1] = item_of(m)
  end
  local total = tonumber(doc.total) or #items
  return { ok = true, data = { items = items, total = total, pages = math.max(1, math.ceil(total / PAGE_SIZE)) } }
end

methods.detail = function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = true, data = {} }
  end
  local m, err = get_json(API .. "/manga/" .. id)
  if not m then
    return { ok = false, error = err }
  end
  return {
    ok = true,
    data = {
      id = id,
      name = clean(m.title),
      cover = cover_of(m),
      status = host.text.normalize_status(tostring(m.status or "")),
      tags = {},
      release_at = 0,
      authors = (type(m.author) == "string" and m.author ~= "") and { clean(m.author) } or {},
      artists = (type(m.artist) == "string" and m.artist ~= "") and { clean(m.artist) } or {},
      description = clean(m.description),
      url = SITE .. "/manga/" .. id,
    },
  }
end

methods.chapters = function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = true, data = {} }
  end
  local rows, err = get_json(API .. "/manga/" .. id .. "/chapters")
  if type(rows) ~= "table" then
    return { ok = false, error = err }
  end
  local out = {}
  for _, ch in ipairs(rows) do
    local number = tonumber(ch.number) or 0
    local title = "Chapter " .. numstr(number)
    if ch.volume ~= nil then
      title = "Vol " .. numstr(ch.volume) .. " " .. title
    end
    if type(ch.name) == "string" and ch.name ~= "" then
      title = title .. " - " .. clean(ch.name)
    end
    out[#out + 1] = {
      id = table.concat({ id, tostring(ch.id), numstr(ch.version), numstr(ch.length) }, "~"),
      number = number,
      title = title,
      release_at = tonumber(host.text.date_epoch(tostring(ch.uploadTime or ""))) or 0,
      pages = tonumber(ch.length) or 0,
    }
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

methods.pages = function(params)
  local id = tostring(params.id or params.chapter or "")
  local manga, chapter, version, length = id:match("^([^~]+)~([^~]+)~([^~]+)~([^~]+)$")
  if not manga then
    return { ok = true, data = {} }
  end
  local out = {}
  for n = 1, (tonumber(length) or 0) do
    out[#out + 1] = API .. "/media/" .. manga .. "/" .. chapter .. "/" .. n .. ".jpg?version=" .. version
  end
  return { ok = true, data = out }
end

-- The API exposes no genre taxonomy; the stub keeps the search page's
-- /plugin/<id>/genres probe from flagging the plugin as errored.
methods.genres = function()
  return { ok = true, data = {} }
end

local M = {
  search = methods.search,
  detail = methods.detail,
  chapters = methods.chapters,
  pages = methods.pages,
  genres = methods.genres,
}

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "monochrome: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
