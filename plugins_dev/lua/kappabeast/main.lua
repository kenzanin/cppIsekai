-- KappaBeast (kappabeast.com). Strapi content API behind an X-API-Key header:
-- every reply is {data, meta}; chapters carry their pages as an htmlContent
-- blob of blogger <img> tags, not a page array.
local SITE = host.plugin.param("site_url") or "https://kappabeast.com"
local API = host.plugin.param("api") or "https://api.kappabeast.com/api/content"
local CDN = host.plugin.param("cdn") or "https://strapi.kappabeast.com"
local KEY = host.plugin.param("api_key") or ""
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/158.0.0.0 Safari/537.36"

local OPTS = {
  timeout_ms = 45000,
  accept = "application/json, text/plain, */*",
  user_agent = UA,
  headers = { ["X-API-Key"] = KEY, Origin = SITE, Referer = SITE .. "/" },
}

local function get_json(path)
  local ok, body = pcall(host.http.fetch_body, API .. path, OPTS)
  if not ok or type(body) ~= "string" or body == "" then
    return nil, "fetch failed"
  end
  local dec, doc = pcall(json.decode, body)
  if not dec or type(doc) ~= "table" or type(doc.data) ~= "table" then
    return nil, "invalid JSON body"
  end
  return doc
end

local function clean(s)
  return host.text.trim(host.text.unescape(tostring(s or "")))
end

-- Media urls are relative to the Strapi host, page urls are absolute.
local function abs(u)
  u = tostring(u or "")
  if u == "" then
    return ""
  end
  if u:find("^https?://") then
    return u
  end
  return CDN .. (u:sub(1, 1) == "/" and u or "/" .. u)
end

local function cover_of(m)
  local media = type(m.media) == "table" and m.media[1] or nil
  local img = type(media) == "table" and media.coverImage or nil
  if type(img) ~= "table" then
    return ""
  end
  local fmts = type(img.formats) == "table" and img.formats or {}
  local large = type(fmts.large) == "table" and fmts.large.url or nil
  return abs(large or img.url or "")
end

local function tags_of(m)
  local out = {}
  for _, c in ipairs(type(m.category) == "table" and m.category or {}) do
    local name = clean(type(c) == "table" and c.name or "")
    if name ~= "" then
      out[#out + 1] = name
    end
  end
  return out
end

-- A saved id may be the slug (the site's routes) or the documentId (the API
-- key); the site's own client tries slug first, then documentId.
local function resolve_manga(id)
  for _, key in ipairs({ "slug", "documentId" }) do
    local doc = get_json("/mangas?filters[" .. key .. "][$eq]=" .. host.url_encode(id) ..
      "&populate[media][populate]=*&populate[category][fields][0]=name&pagination[pageSize]=1")
    if doc and type(doc.data[1]) == "table" then
      return doc.data[1]
    end
  end
  return nil
end

local function slug_of(id)
  return tostring(id or ""):gsub("^https?://[^/]+", ""):gsub("^/+", ""):gsub("^series/", ""):gsub("[?#].*$", ""):gsub("/+$", "")
end

local function split_tags(s)
  local out = {}
  for raw in tostring(s or ""):gmatch("[^,]+") do
    local t = clean(raw)
    if t ~= "" then
      out[#out + 1] = t
    end
  end
  return out
end

local search = function(p)
  local q = clean(p.title or p.query or p.q)
  local page = math.max(1, tonumber(p.page) or 1)
  local limit = math.max(1, tonumber(p.limit) or 24)
  local parts = {
    "populate[media][populate]=*",
    "populate[category][fields][0]=name",
    "pagination[page]=" .. page,
    "pagination[pageSize]=" .. limit,
  }
  if q ~= "" then
    parts[#parts + 1] = "filters[title][$containsi]=" .. host.url_encode(q)
  end
  for i, tag in ipairs(split_tags(p.tags or p.genres)) do
    parts[#parts + 1] = "filters[category][name][$in][" .. (i - 1) .. "]=" .. host.url_encode(tag)
  end
  local doc, err = get_json("/mangas?" .. table.concat(parts, "&"))
  if not doc then
    return { ok = false, error = err }
  end
  local items = {}
  for _, m in ipairs(doc.data) do
    local slug = tostring(m.slug or "")
    items[#items + 1] = {
      id = slug,
      slug = slug,
      name = clean(m.title),
      cover = cover_of(m),
      description = clean(m.description),
      status = host.text.normalize_status(tostring(m.manga_status or "")),
      url = SITE .. "/series/" .. slug,
    }
  end
  local meta = type(doc.meta) == "table" and doc.meta.pagination or {}
  return {
    ok = true,
    data = {
      items = items,
      total = tonumber(meta.total) or #items,
      pages = tonumber(meta.pageCount) or 1,
      page = page,
    },
  }
end

local detail = function(p)
  local id = slug_of(clean(p.id or p.slug or p.url or ""))
  if id == "" then
    return { ok = false, error = "kappabeast: missing id" }
  end
  local m = resolve_manga(id)
  if type(m) ~= "table" then
    return { ok = false, error = "title not found" }
  end
  local slug = tostring(m.slug or id)
  local tags = tags_of(m)
  return {
    ok = true,
    data = {
      name = clean(m.title),
      description = clean(m.description),
      cover = cover_of(m),
      status = host.text.normalize_status(tostring(m.manga_status or "")),
      tags = tags,
      url = SITE .. "/series/" .. slug,
      document_id = tostring(m.documentId or ""),
    },
  }
end

local chapters = function(p)
  local id = slug_of(clean(p.id or p.slug or p.url or ""))
  if id == "" then
    return { ok = false, error = "kappabeast: missing id" }
  end
  -- Resolve first: the list filters on documentId, and a slug-shaped id has
  -- no documentId of its own (design D2).
  local m = resolve_manga(id)
  if type(m) ~= "table" then
    return { ok = false, error = "title not found" }
  end
  local slug = tostring(m.slug or id)
  local doc_id = tostring(m.documentId or "")
  local out, page, pages = {}, 1, 1
  repeat
    local doc, err = get_json("/chapters?filters[manga][documentId][$eq]=" .. host.url_encode(doc_id) ..
      "&sort[0]=number:asc&pagination[page]=" .. page ..
      "&pagination[pageSize]=100&fields[0]=number&fields[1]=title&fields[2]=documentId&fields[3]=publishedAt")
    if not doc then
      if page == 1 then
        return { ok = false, error = err }
      end
      break
    end
    local meta = type(doc.meta) == "table" and doc.meta.pagination or {}
    pages = tonumber(meta.pageCount) or 1
    for _, c in ipairs(doc.data) do
      local num = tonumber(c.number) or 0
      local title = clean(c.title)
      if title == "" then
        title = "Chapter " .. string.format("%g", num)
      end
      out[#out + 1] = {
        id = tostring(c.documentId or ""),
        number = num,
        title = title,
        release_at = host.text.date_epoch(tostring(c.publishedAt or "")) or 0,
        url = SITE .. "/reader/" .. slug .. "/" .. string.format("%g", num),
      }
    end
    page = page + 1
  until page > pages
  return { ok = true, data = out }
end

-- Chapters ship their pages as one htmlContent blob; the reader's own JS
-- rewrites /s<w>/ to /s0/ for full resolution, so the plugin does the same.
local pages = function(p)
  local id = clean(p.id or p.ch_id or p.chapter or "")
  if id == "" then
    return { ok = false, error = "kappabeast: missing chapter id" }
  end
  local doc, err = get_json("/chapters?filters[documentId][$eq]=" .. host.url_encode(id) ..
    "&fields[0]=htmlContent&fields[1]=number&pagination[pageSize]=1")
  if not doc then
    return { ok = false, error = err }
  end
  local c = doc.data[1]
  if type(c) ~= "table" then
    return { ok = false, error = "chapter not found" }
  end
  local out, seen = {}, {}
  for u in tostring(c.htmlContent or ""):gmatch('src="([^"]+)"') do
    u = u:gsub("/s%d+/", "/s0/")
    if u ~= "" and not seen[u] then
      seen[u] = true
      out[#out + 1] = u
    end
  end
  if #out == 0 then
    return { ok = false, error = "chapter has no pages" }
  end
  return { ok = true, data = out }
end

-- The site has no genre endpoint: the category list is the union of the
-- categories the titles carry, which is exactly what its own filter shows.
local genres = function(_)
  local doc, err = get_json("/mangas?populate[category][fields][0]=name&pagination[pageSize]=200&fields[0]=slug")
  if not doc then
    return { ok = false, error = err }
  end
  local seen, out = {}, {}
  for _, m in ipairs(doc.data) do
    for _, name in ipairs(tags_of(m)) do
      if not seen[name] then
        seen[name] = true
        out[#out + 1] = name
      end
    end
  end
  table.sort(out)
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages, genres = genres }

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "kappabeast: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
