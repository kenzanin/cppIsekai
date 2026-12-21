-- tsukicomics.com: public /api/series catalogue + details; search filters
-- the catalogue locally (the site has no search endpoint). Reader strips are
-- tiled in the upstream Android app; here each strip is served as its own page.
-- ponytail: no client-side detiling; add host image transform if tiles look wrong.
local API = "https://tsukicomics.com/api"
local SITE = "https://tsukicomics.com"

local function trim(s) return host.text.trim(tostring(s or "")) end
local function split_list(s)
  local out = {}
  for raw in tostring(s or ""):gmatch("[^,]+") do
    local v = trim(raw)
    if v ~= "" then out[#out + 1] = v end
  end
  return out
end
local function epoch(s) return tonumber(host.text.date_epoch(tostring(s or ""))) or 0 end
local function get_json(url)
  local v, err = host.http.get_json(url, { accept = "application/json" })
  if err ~= nil then return nil, err end
  return v
end

local function item(s)
  return {
    id = trim(s.id), name = trim(s.title), cover = trim(s.coverImage),
    status = host.text.normalize_status(tostring(s.status or "")),
    url = SITE .. "/series/" .. trim(s.id),
  }
end

local function catalogue()
  local d, err = get_json(API .. "/series")
  if not d then return nil, err or "tsukicomics: catalogue failed" end
  return d.series or {}
end

local function search(params)
  local q = trim(params.title or params.query or params.q or ""):lower()
  local list, err = catalogue()
  if not list then return { ok = false, error = err } end
  local items = {}
  for _, s in ipairs(list) do
    local hay = (trim(s.title) .. " " .. trim(s.alternativeTitles) .. " " .. trim(s.author) .. " " .. trim(s.genre)):lower()
    if q == "" or hay:find(q, 1, true) then items[#items + 1] = item(s) end
  end
  return { ok = true, data = { items = items, total = #items } }
end

local function detail(params)
  local id = trim(params.id or "")
  if id == "" then return { ok = false, error = "tsukicomics: missing id" } end
  local d, err = get_json(API .. "/series/" .. host.url_encode(id))
  if not d or type(d.series) ~= "table" then return { ok = false, error = err or "tsukicomics: detail failed" } end
  local s = d.series
  local tags = {}
  for _, v in ipairs(split_list(s.type)) do tags[#tags + 1] = v end
  for _, v in ipairs(split_list(s.genre)) do tags[#tags + 1] = v end
  for _, v in ipairs(split_list(s.tags)) do tags[#tags + 1] = v end
  return { ok = true, data = {
    id = trim(s.id), name = trim(s.title), cover = trim(s.coverImage),
    status = host.text.normalize_status(tostring(s.status or "")),
    description = trim(s.description), tags = tags,
    authors = split_list(s.author), artists = split_list(s.artist),
    release_at = 0, url = SITE .. "/series/" .. trim(s.id),
  } }
end

local function chapters(params)
  local id = trim(params.id or "")
  if id == "" then return { ok = true, data = {} } end
  local d, err = get_json(API .. "/series/" .. host.url_encode(id))
  if not d or type(d.series) ~= "table" then return { ok = false, error = err or "tsukicomics: chapters failed" } end
  local out = {}
  for _, c in ipairs(d.series.chapters or {}) do
    local n = tonumber(c.chapterNumber) or 0
    local title = "Chapter " .. tostring(n)
    if trim(c.title) ~= "" then title = title .. ": " .. trim(c.title) end
    out[#out + 1] = { id = id .. "~" .. trim(c.id), number = n, title = title,
                      release_at = epoch(c.publishedAt), pages = 0 }
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return { ok = true, data = out }
end

local function pages(params)
  local series, id = tostring(params.id or ""):match("^(.-)~(.-)$")
  if not series or not id or id == "" then return { ok = false, error = "tsukicomics: bad chapter id" } end
  local d, err = get_json(API .. "/series/" .. host.url_encode(series) .. "/chapters/" .. host.url_encode(id))
  if not d or type(d.chapter) ~= "table" then return { ok = false, error = err or "tsukicomics: pages failed" } end
  local out = {}
  for _, p in ipairs(d.chapter.pages or {}) do
    if type(p.reader) == "table" then
      for _, strip in ipairs(p.reader.strips or {}) do
        if trim(strip.url) ~= "" then out[#out + 1] = trim(strip.url) end
      end
    end
  end
  if #out == 0 then return { ok = false, error = "tsukicomics: no pages" } end
  return { ok = true, data = out }
end

local methods = { search = search, detail = detail, chapters = chapters, pages = pages }
function handle(req)
  local fn = methods[req.method]
  if not fn then return { ok = false, error = "tsukicomics: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
