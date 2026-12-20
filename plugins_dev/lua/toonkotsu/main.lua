-- toonkotsu.com: Next.js site, plain JSON endpoints behind it. Since 2026-12
-- every path (/api/*, /manga/*, /read/*) answers curl with a Cloudflare managed
-- challenge, so each fetch falls back to the app-local browser: navigate, wait
-- out "Just a moment", read the settled document. Listing rides /api/browse,
-- never /api/search:
-- search?q= caps at 8 relevance hits with no paging, browse?q= returns the same
-- relevance order with {items,total,page,pages} and accepts a tags= filter.
--
-- /api/browse pages are fixed 36-row blocks and `limit` only truncates a block
-- (page=2&limit=12 starts where page=2&limit=36 starts; limit>36 -> {"error":
-- "bad"}). So the host window is mapped onto blocks and sliced locally, and the
-- host limit is never passed upstream.
local SITE = "https://toonkotsu.com"
local IMG = "https://img.toonkotsu.com"
local BLOCK = 36
local OPTS = { timeout_ms = 30000 }

-- The challenge only clears in a real browser; curl stays first for speed.
local function browser(u, script)
  if not host.browser.call("goto", { url = u }) then
    return nil
  end
  host.browser.call("wait", { expression = "!document.title.includes('Just a moment')", timeout_ms = 45000 })
  host.browser.call("wait", { expression = "document.readyState == 'complete'", timeout_ms = 20000 })
  local out = host.browser.call("evaluate", { script = script })
  if type(out) == "string" and #out > 0 then
    return out
  end
  return nil
end

local HTML = "document.documentElement.outerHTML"
local TEXT = "document.body ? document.body.innerText : ''"

local function get(u)
  local body, err = host.http.fetch_body(u, OPTS)
  if type(body) == "string" and #body > 0 then
    return body
  end
  body = browser(u, HTML)
  if body then
    return body
  end
  return nil, "toonkotsu: fetch failed " .. tostring(err)
end

local function get_json(u)
  local doc, err = host.http.get_json(u, OPTS)
  if type(doc) == "table" then
    return doc
  end
  local ok, parsed = pcall(json.decode, browser(u, TEXT) or "")
  if ok and type(parsed) == "table" then
    return parsed
  end
  return nil, "toonkotsu: bad json " .. tostring(err)
end

-- RSC payloads live inside self.__next_f.push([1,"..."]) as JS string literals;
-- collapsing \" and \\ is enough for the embedded objects to parse.
local function rsc(html)
  return (html:gsub('\\"', '"'):gsub('\\\\', '\\'))
end

local function intstr(n)
  return string.format("%d", math.floor(tonumber(n) or 0))
end

local function text(s)
  return (host.text.strip_html(tostring(s or "")):gsub("%s+", " "))
end

local function cover_url(id, file)
  if type(file) ~= "string" or file == "" then
    return ""
  end
  if file:match("^https?://") then
    return file
  end
  return IMG .. "/api/cover/" .. id .. "/" .. file .. "?s=512"
end

-- Host window (page,limit) -> site block range + in-block offset (D2).
local function window_plan(page, limit)
  local start = (page - 1) * limit
  local first = math.floor(start / BLOCK) + 1
  local last = math.floor((start + limit - 1) / BLOCK) + 1
  return first, last, start - (first - 1) * BLOCK
end

local function item_of(m)
  local id = tostring(m.id or "")
  return {
    id = id,
    name = text(m.title),
    cover = cover_url(id, m.cover),
    status = host.text.normalize_status(tostring(m.status or "")),
  }
end

local function browse_url(q, tags, page)
  local parts = { "page=" .. intstr(page) }
  if q ~= "" then
    parts[#parts + 1] = "q=" .. host.url_encode(q)
  end
  if tags ~= "" then
    parts[#parts + 1] = "tags=" .. host.url_encode(tags)
  end
  return SITE .. "/api/browse?" .. table.concat(parts, "&")
end

local function search(p)
  local q = host.text.trim(tostring(p.title or p.query or p.q or ""))
  local tags = tostring(p.tags or "")
  if type(p.tags) == "table" then
    tags = table.concat(p.tags, ",")
  end
  local page = math.max(1, tonumber(p.page) or 1)
  local limit = math.max(1, tonumber(p.limit) or 12)
  local first, last, offset = window_plan(page, limit)
  local rows, total = {}, nil
  for block = first, last do
    local doc, err = get_json(browse_url(q, tags, block))
    if not doc then
      return { ok = false, error = err }
    end
    total = total or tonumber(doc.total)
    for _, m in ipairs(doc.items or {}) do
      rows[#rows + 1] = m
    end
  end
  local items = {}
  for i = offset + 1, math.min(offset + limit, #rows) do
    items[#items + 1] = item_of(rows[i])
  end
  -- total only: the site pages at 36/block, the host at its own PAGE, so a
  -- site page count would be off by the ratio (D2).
  return { ok = true, data = { items = items, total = total or #items } }
end

local function detail(p)
  local id = tostring(p.id or "")
  if id == "" then
    return { ok = false, error = "toonkotsu: missing id" }
  end
  local doc, err = get_json(SITE .. "/api/titles?ids=" .. host.url_encode(id))
  local m = type(doc) == "table" and (doc.items or {})[1] or nil
  if type(m) ~= "table" then
    return { ok = false, error = err or ("toonkotsu: unknown title " .. id) }
  end
  -- The description lives only in the page's schema.org blob; the RSC payload
  -- repeats the API fields but not the synopsis.
  local html = get(SITE .. "/manga/" .. id)
  local ld = {}
  if html then
    local blob = host.text.json_blob(html, "application/ld+json")
    if blob then
      local okj, parsed = pcall(json.decode, blob)
      if okj and type(parsed) == "table" then
        ld = parsed
      end
    end
  end
  local tags = {}
  for _, t in ipairs(type(m.tagNames) == "table" and m.tagNames or {}) do
    tags[#tags + 1] = text(t)
  end
  local authors = {}
  for _, a in ipairs(type(m.authors) == "table" and m.authors or {}) do
    authors[#authors + 1] = text(a)
  end
  local artists = {}
  for _, a in ipairs(type(m.artists) == "table" and m.artists or {}) do
    artists[#artists + 1] = text(a)
  end
  return { ok = true, data = {
    id = id,
    name = text(m.title),
    alt_name = text(m.altTitle),
    description = text(ld.description),
    cover = cover_url(id, m.cover),
    status = host.text.normalize_status(tostring(m.status or "")),
    tags = tags,
    authors = authors,
    artists = artists,
    release_at = tonumber(host.text.date_epoch(tostring(ld.startDate or m.addedAt or ""))) or 0,
    url = SITE .. "/manga/" .. id,
  } }
end

-- /api/chapters/<id> already carries full ids and flags duplicate releases of
-- the same number with `alt: true` (Overgeared: 750 rows, 304 alt). Keep the
-- canonical (non-alt) row per number, ascending.
local function chapters_of(rows)
  local out, seen = {}, {}
  for _, c in ipairs(type(rows) == "table" and rows or {}) do
    if type(c) == "table" and c.id then
      local num = tonumber(c.number)
      if num then
        local prev = seen[num]
        if prev == nil or (prev.alt and not c.alt) then
          seen[num] = c
        end
      end
    end
  end
  for num, c in pairs(seen) do
    local title = text(c.title)
    if title == "" then
      title = "Chapter " .. tostring(num)
    end
    out[#out + 1] = {
      id = tostring(c.id),
      number = num,
      title = title,
      release_at = tonumber(host.text.date_epoch(tostring(c.date or ""))) or 0,
      pages = tonumber(c.pages) or 0,
    }
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return out
end

local function chapters(p)
  local id = tostring(p.id or "")
  if id == "" then
    return { ok = false, error = "toonkotsu: missing id" }
  end
  local doc, err = get_json(SITE .. "/api/chapters/" .. host.url_encode(id))
  if not doc then
    return { ok = false, error = err }
  end
  local out = chapters_of(doc.chapters)
  if #out == 0 then
    return { ok = false, error = "toonkotsu: no chapters for " .. id }
  end
  return { ok = true, data = out }
end

-- Page URLs are not listed anywhere: the reader page carries the chapter's page
-- count and every page lives at img/api/page/<chapterId>/data/<n>, 0-based
-- (data/<count> is a 404). Some pages answer image/svg+xml wrapping a base64
-- AVIF; vips decodes both, so no host-side special case.
local function pages_of(cid, count)
  local out = {}
  for i = 0, count - 1 do
    out[#out + 1] = IMG .. "/api/page/" .. cid .. "/data/" .. intstr(i)
  end
  return out
end

local function pages(p)
  local cid = host.text.trim(tostring(p.id or p.ch_id or ""))
  if cid == "" then
    return { ok = false, error = "toonkotsu: missing chapter id" }
  end
  local html, err = get(SITE .. "/read/" .. cid)
  if not html then
    return { ok = false, error = err }
  end
  local blob = host.text.json_blob(rsc(html), '"chapter":')
  if not blob then
    return { ok = false, error = "toonkotsu: no chapter block for " .. cid }
  end
  local okj, ch = pcall(json.decode, blob)
  local count = okj and type(ch) == "table" and tonumber(ch.pages) or nil
  if not count or count < 1 then
    return { ok = false, error = "toonkotsu: no page count for " .. cid }
  end
  return { ok = true, data = pages_of(cid, count) }
end

-- The browse tags= filter takes genre names; /api/tags groups the vocabulary
-- into genre/theme/content/format, so only genre names are offered as chips.
local function genres()
  local doc, err = get_json(SITE .. "/api/tags")
  if not doc then
    return { ok = false, error = err }
  end
  local out = {}
  for _, t in ipairs(doc.tags or {}) do
    if type(t) == "table" and t.group == "genre" and t.name then
      out[#out + 1] = text(t.name)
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
  -- probe surface for the hermetic test (no network)
  window_of = function(p) return { ok = true, data = { plan = { window_plan(tonumber(p.page) or 1, tonumber(p.limit) or 12) } } } end,
  chapters_of = function(p) return { ok = true, data = chapters_of(p.rows) } end,
  pages_of = function(p) return { ok = true, data = pages_of(tostring(p.cid or ""), tonumber(p.count) or 0) } end,
}

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "toonkotsu: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
