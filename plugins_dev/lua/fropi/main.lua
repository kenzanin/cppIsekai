-- fropi.net: JSON API on api.fropi.net/v1, cursor-paged series/chapters.
-- CDN images need the site as Referer (manifest image_referer).
local API = "https://api.fropi.net/v1"
local SITE = "https://fropi.net"

local function trim(s) return host.text.trim(tostring(s or "")) end
local function names(t)
  local out = {}
  if type(t) == "table" then
    for _, v in ipairs(t) do
      v = trim(v)
      if v ~= "" then out[#out + 1] = v end
    end
  end
  return out
end
local function epoch(s) return tonumber(host.text.date_epoch(tostring(s or ""))) or 0 end
local function get_json(url)
  local v, err = host.http.get_json(url, { accept = "application/json" })
  if err ~= nil then return nil, err end
  return v
end

-- Cursor paging is stateless host-side: replay from the start for page N.
-- ponytail: cap 10 hops; upgrade to a per-plugin cursor cache if deep paging matters.
local function cursor_page(url, page)
  local cur, data = nil, nil
  for hop = 1, math.max(1, page) do
    local u = cur and (url .. (url:find("?", 1, true) and "&" or "?") .. "cursor=" .. host.url_encode(cur)) or url
    data = get_json(u)
    if not data then return nil end
    cur = data.nextCursor
    if hop < page and not cur then return { items = {}, nextCursor = nil } end
  end
  return data
end

local function item(s)
  return {
    id = trim(s.slug),
    name = trim(s.title),
    cover = type(s.cover) == "table" and trim(s.cover.url) or trim(s.cover),
    status = host.text.normalize_status(tostring(s.status or "")),
    url = SITE .. "/series/" .. trim(s.slug),
  }
end

local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  local limit = math.min(50, math.max(1, tonumber(params.limit) or 24))
  local url = API .. "/series?limit=" .. limit .. "&sort=popularity"
  if q ~= "" then url = url .. "&q=" .. host.url_encode(q) end
  local data, err = cursor_page(url, page)
  if not data then return { ok = false, error = err or "fropi: search failed" } end
  local items = {}
  for _, s in ipairs(data.items or {}) do items[#items + 1] = item(s) end
  return { ok = true, data = { items = items, total = #items + (data.nextCursor and limit or 0) } }
end

local function detail(params)
  local slug = trim(params.id or "")
  if slug == "" then return { ok = false, error = "fropi: missing id" } end
  local d, err = get_json(API .. "/series/" .. host.url_encode(slug))
  if not d then return { ok = false, error = err or "fropi: detail failed" } end
  local tags = names(d.genres)
  for _, t in ipairs(names(d.tags)) do tags[#tags + 1] = t end
  return { ok = true, data = {
    id = trim(d.slug), name = trim(d.title),
    cover = type(d.cover) == "table" and trim(d.cover.url) or "",
    status = host.text.normalize_status(tostring(d.status or "")),
    description = trim(d.description), tags = tags,
    authors = names(d.authors), artists = names(d.artists),
    release_at = 0, url = SITE .. "/series/" .. trim(d.slug),
  } }
end

local function chapters(params)
  local slug = trim(params.id or "")
  if slug == "" then return { ok = true, data = {} } end
  local url = API .. "/series/" .. host.url_encode(slug) .. "/chapters?limit=100"
  local out, cursor, hops = {}, nil, 0
  repeat
    local u = cursor and (url .. "&cursor=" .. host.url_encode(cursor)) or url
    local data = get_json(u)
    if not data then break end
    for _, c in ipairs(data.items or {}) do
      if not (type(c.access) == "table" and c.access.locked) then
        local n = tonumber(c.number) or 0
        local title = "Chapter " .. tostring(n)
        if c.title and trim(c.title) ~= "" then title = title .. ": " .. trim(c.title) end
        if c.season then title = "Season " .. tostring(c.season) .. " " .. title end
        out[#out + 1] = { id = slug .. "~" .. trim(c.id), number = n, title = title,
                          release_at = epoch(c.publishedAt), pages = tonumber(c.pageCount) or 0 }
      end
    end
    cursor = data.nextCursor
    hops = hops + 1
  until not cursor or hops >= 10
  table.sort(out, function(a, b) return a.number < b.number end)
  return { ok = true, data = out }
end

local function pages(params)
  local slug, id = tostring(params.id or ""):match("^(.-)~(.-)$")
  if not slug or not id or id == "" then return { ok = false, error = "fropi: bad chapter id" } end
  local d, err = get_json(API .. "/series/" .. host.url_encode(slug) .. "/chapters/" .. host.url_encode(id))
  if not d then return { ok = false, error = err or "fropi: pages failed" } end
  if type(d.access) == "table" and d.access.locked then
    return { ok = false, error = "fropi: chapter locked" }
  end
  local out = {}
  for _, p in ipairs(d.pages or {}) do out[#out + 1] = trim(p.url) end
  if #out == 0 then return { ok = false, error = "fropi: no pages" } end
  return { ok = true, data = out }
end

local methods = { search = search, detail = detail, chapters = chapters, pages = pages }
function handle(req)
  local fn = methods[req.method]
  if not fn then return { ok = false, error = "fropi: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
