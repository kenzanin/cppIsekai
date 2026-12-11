-- topmanga.world: Next.js front end over a public JSON API (/api/app/v1/*).
-- Port of keiyoushi extension-source/src/en/topmanga (Topmanga.kt + Dto.kt).
--
-- The chapter-pages endpoint caps at 3 pages unless the request carries an
-- X-App-Install id (site rate-limits per install: 12 chapter reads/minute), so
-- a UUID is minted once and persisted in host.storage, then sent on every call.
local API = host.plugin.param("api") or "https://topmanga.world/api/app/v1"
local SITE = host.plugin.param("site_url") or "https://topmanga.world"
local OPTS = {
  timeout_ms = 45000,
  accept = "application/json, text/plain, */*",
  headers = { Referer = SITE .. "/" },
}

local function install_id()
  local id = host.storage.get("install_id")
  if id and #id > 0 then
    return id
  end
  -- Deterministic-shaped UUIDv4 from the host clock: no rng binding needed.
  local hex = host.crypto.md5_hex(tostring(host.now()) .. ":" .. tostring({}):sub(8))
  id = hex:sub(1, 8) .. "-" .. hex:sub(9, 12) .. "-4" .. hex:sub(14, 16) .. "-"
    .. hex:sub(17, 20) .. "-" .. hex:sub(21, 32)
  host.storage.set("install_id", id)
  return id
end

local function get_json(path)
  local opts = {
    timeout_ms = OPTS.timeout_ms,
    accept = OPTS.accept,
    headers = {
      Referer = OPTS.headers.Referer,
      ["X-App-Install"] = install_id(),
    },
  }
  local doc, err = host.http.get_json(API .. path, opts)
  if type(doc) ~= "table" then
    return nil, "topmanga: bad json " .. tostring(err)
  end
  return doc
end

local function text(s)
  return host.text.unescape(host.text.trim(tostring(s or "")))
end

local function card(it)
  if type(it) ~= "table" or type(it.slug) ~= "string" or it.slug == "" then
    return nil
  end
  return {
    id = it.slug,
    name = text(it.title),
    cover = it.cover or "",
    status = host.text.normalize_status(tostring(it.status or "")),
    url = it.url or (SITE .. "/manga/" .. it.slug),
  }
end

local function search(p)
  local q = text(p.title or p.query or p.q or "")
  local page = math.max(1, tonumber(p.page) or 1)
  local doc, err
  if q ~= "" then
    doc, err = get_json("/search?q=" .. host.url_encode(q) .. "&page=" .. page)
  else
    local tags = p.tags or p.genres or {}
    if type(tags) == "string" then
      tags = { tags }
    end
    local path = "/list?sort=popular&page=" .. page
    if type(tags) == "table" and #tags > 0 then
      path = path .. "&genre=" .. host.url_encode(tostring(tags[1]))
    end
    doc, err = get_json(path)
  end
  if not doc then
    return { ok = false, error = err }
  end
  local items = {}
  for _, it in ipairs(doc.items or {}) do
    local row = card(it)
    if row then
      items[#items + 1] = row
    end
  end
  -- hasNext is the only paging signal; no total is published.
  local pages = page + (doc.hasNext and 1 or 0)
  return { ok = true, data = { items = items, total = #items, pages = pages } }
end

local function detail(p)
  local id = text(p.id or "")
  if id == "" then
    return { ok = false, error = "topmanga: missing id" }
  end
  local s, err = get_json("/series/" .. host.url_encode(id))
  if not s then
    return { ok = false, error = err }
  end
  local genres = {}
  for _, g in ipairs(s.genres or {}) do
    genres[#genres + 1] = host.text.trim(tostring(g):gsub("%-", " "))
  end
  local authors = {}
  for _, a in ipairs(s.authors or {}) do
    authors[#authors + 1] = text(a)
  end
  local release_at = 0
  if tonumber(s.releaseYear) then
    -- first second of the release year (UTC)
    release_at = math.floor(host.text.date_epoch(tostring(s.releaseYear) .. "-01-01") or 0)
  end
  return {
    ok = true,
    data = {
      id = s.slug or id,
      name = text(s.title),
      alt_name = #(s.altTitles or {}) > 0 and text(s.altTitles[1]) or "",
      cover = s.cover or "",
      description = host.text.strip_html(tostring(s.description or "")),
      status = host.text.normalize_status(tostring(s.status or "")),
      tags = genres,
      authors = authors,
      release_at = release_at,
      url = s.url or (SITE .. "/manga/" .. (s.slug or id)),
    },
  }
end

local function chapters(p)
  local id = text(p.id or "")
  if id == "" then
    return { ok = false, error = "topmanga: missing id" }
  end
  local s, err = get_json("/series/" .. host.url_encode(id))
  if not s then
    return { ok = false, error = err }
  end
  local out, seen = {}, {}
  for _, c in ipairs(s.chapters or {}) do
    local num = tonumber(c.number)
    if num and not seen[num] then
      seen[num] = true
      local name = text(c.name)
      if name == "" then
        name = "Chapter " .. tostring(num)
      end
      out[#out + 1] = {
        id = (s.slug or id) .. ":" .. tostring(c.number),
        number = num,
        title = name,
        release_at = math.floor((tonumber(c.publishedAt) or 0) / 1000),
        pages = 0,
        url = c.url or "",
      }
    end
  end
  if #out == 0 then
    return { ok = false, error = "topmanga: no chapters for " .. id }
  end
  table.sort(out, function(a, b)
    return a.number < b.number
  end)
  return { ok = true, data = out }
end

-- pages: /series/<slug>/<number> -> {"pages":[url,...],"referer":"..."}.
-- The referer field is the site root; the plugin's image_referer already
-- covers it, so the body is only harvested for pages.
local function pages(p)
  local composite = text(p.id or "")
  local slug, number = composite:match("^([^:]+):(.+)$")
  if not slug then
    return { ok = false, error = "topmanga: chapter id must be slug:number, got " .. composite }
  end
  local doc, err = get_json("/series/" .. host.url_encode(slug) .. "/" .. host.url_encode(number))
  if not doc then
    return { ok = false, error = err }
  end
  local out = {}
  for _, u in ipairs(doc.pages or {}) do
    if type(u) == "string" and u ~= "" then
      out[#out + 1] = u
    end
  end
  if #out == 0 then
    return { ok = false, error = "topmanga: no pages for " .. composite }
  end
  return { ok = true, data = out }
end

-- /genres is a bare array of {slug,count}. The chip row is plain strings and
-- hands the picked value back as `tags`, which the list endpoint expects as
-- the slug -- so the slug is the label (no name round-trip needed).
local function genres()
  local doc = host.http.get_json(API .. "/genres", {
    timeout_ms = 45000,
    accept = OPTS.accept,
    headers = { Referer = SITE .. "/" },
  })
  local out = {}
  if type(doc) == "table" then
    for _, g in ipairs(doc) do
      if type(g) == "table" and type(g.slug) == "string" and g.slug ~= "" then
        out[#out + 1] = g.slug
      end
    end
  end
  return { ok = true, data = out }
end

local M = {
  search = search,
  detail = detail,
  chapters = chapters,
  pages = pages,
  genres = genres,
  -- hermetic probe surface (no network): id minting and slug:number split
  install_id = function()
    return { ok = true, data = { id = install_id() } }
  end,
}

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "topmanga: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
