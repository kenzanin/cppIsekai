-- MangaScroll (mangascroll.app): JSON API aggregator frontend.
-- Uses the site's visitor adult cookie so safe and adult catalogues are both
-- returned; search pagination is the API's opaque nextPage cursor.
local BASE = "https://mangascroll.app"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local MAXHOP = 24

local adult_ready = false

local function trim(s)
  return (tostring(s or ""):gsub("^%s+", ""):gsub("%s+$", ""))
end

local function strip(s)
  return trim(host.text.strip_html(tostring(s or "")))
end

local function abs(u)
  u = tostring(u or "")
  if u == "" then
    return ""
  end
  return host.url_abs(BASE, u)
end

local function epoch(s)
  return tonumber(host.text.date_epoch(tostring(s or ""))) or 0
end

local function ensure_adult()
  if adult_ready then
    return
  end
  adult_ready = true
  pcall(host.http.fetch, BASE .. "/api/adult?lang=en", {
    method = "POST",
    body = '{"adult":true,"confirmAdult":true}',
    headers = { ["Content-Type"] = "application/json" },
    accept = "application/json",
    user_agent = UA,
    cookie = true,
    timeout_ms = 20000,
  })
end

local function get_json(url)
  local ok, body = pcall(host.http.fetch_body, url, {
    timeout_ms = 30000,
    user_agent = UA,
    accept = "application/json",
    cookie = true,
  })
  if not ok or type(body) ~= "string" or #body == 0 then
    return nil, "fetch failed"
  end
  local okj, doc = pcall(json.decode, body)
  if not okj or type(doc) ~= "table" then
    return nil, "invalid JSON body"
  end
  return doc
end

local function add_tags(out, seen, list)
  if type(list) ~= "table" then
    return
  end
  for _, t in ipairs(list) do
    local name = strip(t)
    if name ~= "" and not seen[name] then
      seen[name] = true
      out[#out + 1] = name
    end
  end
end

local function manga_item(it)
  local slug = tostring(it.slug or "")
  local id = slug ~= "" and slug or tostring(it.id or "")
  return {
    id = id,
    slug = id,
    name = strip(it.title or it.englishTitle or it.originalTitle or ""),
    cover = abs(it.cover),
    url = BASE .. "/#/series/" .. id,
    status = host.text.normalize_status(tostring(it.status or "")),
    adult = it.adult == true,
    year = tonumber(it.year) or 0,
  }
end

local function browse_url(q, tags, cursor)
  local url = BASE .. "/api/browse?source=all&lang=en&page=" .. host.url_encode(tostring(cursor))
  if q ~= "" then
    url = url .. "&q=" .. host.url_encode(q)
  end
  if tags ~= "" then
    url = url .. "&inc=" .. host.url_encode(tags)
  end
  return url
end

local function search(p)
  ensure_adult()
  local q = trim(p.q or p.query or p.title or p.name or "")
  local tags = trim(p.tags or "")
  local page = math.max(1, tonumber(p.page) or 1)
  local limit = math.max(1, tonumber(p.limit) or 24)
  local want = page * limit
  local rows = {}
  local total = 0
  local cursor = "1"
  for _ = 1, MAXHOP do
    local doc, err = get_json(browse_url(q, tags, cursor))
    if not doc then
      if #rows == 0 then
        return { ok = false, error = err }
      end
      break
    end
    total = tonumber(doc.total) or total
    for _, it in ipairs(doc.items or {}) do
      if type(it) == "table" and (it.slug or it.id) then
        rows[#rows + 1] = manga_item(it)
      end
    end
    if #rows >= want then
      break
    end
    if not doc.more or type(doc.nextPage) ~= "string" or doc.nextPage == "" then
      break
    end
    cursor = doc.nextPage
  end
  local start = (page - 1) * limit + 1
  local items = {}
  for i = start, math.min(start + limit - 1, #rows) do
    items[#items + 1] = rows[i]
  end
  local pages = total > 0 and math.max(page, math.ceil(total / limit)) or page
  return { ok = true, data = { items = items, total = total > 0 and total or #rows, pages = pages } }
end

local function detail(p)
  local id = trim(p.id or p.slug or "")
  if id == "" then
    return { ok = false, error = "mangascroll: missing id" }
  end
  local doc, err = get_json(BASE .. "/api/series/" .. host.url_encode(id) .. "?lang=en")
  if not doc then
    return { ok = false, error = err }
  end
  local tags, seen = {}, {}
  add_tags(tags, seen, doc.genres)
  add_tags(tags, seen, doc.themes)
  add_tags(tags, seen, doc.formats)

  local authors, artists = {}, {}
  for _, a in ipairs(doc.authors or {}) do
    local name = strip(a)
    if name ~= "" then
      authors[#authors + 1] = name
    end
  end
  if #authors == 0 then
    local name = strip(doc.author)
    if name ~= "" then
      authors[1] = name
    end
  end
  for _, a in ipairs(doc.artists or {}) do
    local name = strip(a)
    if name ~= "" then
      artists[#artists + 1] = name
    end
  end

  return {
    ok = true,
    data = {
      id = id,
      name = strip(doc.title or doc.englishTitle or doc.originalTitle or ""),
      description = strip(doc.description or doc.about or ""),
      cover = abs(doc.cover),
      status = host.text.normalize_status(tostring(doc.status or "")),
      tags = tags,
      authors = authors,
      artists = artists,
      release_at = epoch(doc.year),
      adult = doc.adult == true,
      url = BASE .. "/#/series/" .. tostring(doc.slug or id),
    },
  }
end

local function chapters(p)
  local id = trim(p.id or p.slug or "")
  if id == "" then
    return { ok = false, error = "mangascroll: missing id" }
  end
  local doc, err = get_json(BASE .. "/api/series/" .. host.url_encode(id) .. "/chapters?lang=en")
  if not doc then
    return { ok = false, error = err }
  end
  local out = {}
  for _, c in ipairs(doc.chapters or {}) do
    if type(c) == "table" and c.id then
      local number = tonumber(c.number) or 0
      local title = strip(c.title or "")
      if title == "" then
        title = "Chapter " .. tostring(c.number or number)
      end
      out[#out + 1] = {
        id = tostring(c.id),
        number = number,
        title = title,
        release_at = epoch(c.date or c.at),
        pages = tonumber(c.pages) or 0,
      }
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

local function pages(p)
  local cid = trim(p.id or p.ch_id or p.chapter or "")
  if cid == "" then
    return { ok = false, error = "mangascroll: missing chapter id" }
  end
  local doc, err = get_json(
    BASE .. "/api/chapter/" .. host.url_encode(cid) .. "/text?at=0&scan=0&lang=en"
  )
  if not doc then
    return { ok = false, error = err }
  end
  local count = tonumber(doc.count) or #(doc.pages or {})
  if count <= 0 then
    return { ok = false, error = "mangascroll: no pages found" }
  end
  local out = {}
  for i = 1, count do
    out[#out + 1] = BASE .. "/page/" .. host.url_encode(cid) .. "/" .. i .. ".jpg?o=2"
  end
  return { ok = true, data = out }
end

local function genres()
  local doc, err = get_json(BASE .. "/api/tags?lang=en")
  if not doc then
    return { ok = false, error = err }
  end
  local out, seen = {}, {}
  add_tags(out, seen, doc.genre)
  add_tags(out, seen, doc.theme)
  return { ok = true, data = out }
end

local METHODS = {
  search = search,
  detail = detail,
  chapters = chapters,
  pages = pages,
  genres = genres,
}

function handle(req)
  local fn = METHODS[req.method]
  if fn == nil then
    return { ok = false, error = "mangascroll: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
