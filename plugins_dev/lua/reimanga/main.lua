-- reimanga.net: Next.js (RSC) site. Search/detail/chapters ride the JSON API and
-- the RSC payload embedded in the HTML; chapters open on a separate reader origin
-- (inkonthemap.org) reached through a one-shot ticket. That reader ships every
-- chapter as ONE .rpk blob (a concatenation of complete WebP files) plus a size
-- table, so each page URL carries a `#bytes=a-b` slice the /cache/img fetcher
-- turns into a Range GET -- no page-level URLs exist upstream.
local BASE = "https://reimanga.net"
local UA_OPTS = { timeout_ms = 30000 }

local function get(u)
  local body, err = host.http.fetch_body(u, UA_OPTS)
  if not body or #body == 0 then return nil, "reimanga: fetch failed " .. tostring(err) end
  return body
end

-- RSC payloads live inside self.__next_f.push([1,"..."]) as JS string literals:
-- collapsing \" and \\ is enough for the embedded objects/arrays to parse.
local function rsc(html)
  return (html:gsub('\\"', '"'):gsub('\\\\', '\\'))
end

-- Balanced JSON at/after `needle`, quote-aware so braces inside strings
-- (descriptions are prose) do not end the scan early.
local function json_at(s, needle)
  local i = s:find(needle, 1, true)
  if not i then return nil end
  local start = s:find("[%[{]", i)
  if not start then return nil end
  local open = s:sub(start, start)
  local close = open == "{" and "}" or "]"
  local depth, in_str, esc = 0, false, false
  for k = start, #s do
    local ch = s:sub(k, k)
    if in_str then
      if esc then esc = false
      elseif ch == "\\" then esc = true
      elseif ch == '"' then in_str = false end
    elseif ch == '"' then in_str = true
    elseif ch == open then depth = depth + 1
    elseif ch == close then
      depth = depth - 1
      if depth == 0 then
        local ok, v = pcall(json.decode, s:sub(start, k))
        return ok and v or nil
      end
    end
  end
  return nil
end

-- Detail ids are the site's own `/manga/<name_url>-<id>` tail, so search and
-- detail need no extra state; chapters add the chapter id after a colon.
local function split_slug(id)
  local slug, mid = tostring(id):match("^(.-)%-(%d+)$")
  if not slug then return nil end
  return slug, mid
end

-- JSON numbers arrive as doubles; ids must stay integral (82201.0 would
-- corrupt slug/cover URLs and the chapter-id parser).
local function intstr(n)
  return string.format("%d", math.floor(tonumber(n) or 0))
end

local function cover_url(mid)
  return BASE .. "/covers/" .. intstr(mid) .. "/thumb-300.webp"
end

local function detail_of(slugid)
  local html, err = get(BASE .. "/manga/" .. slugid)
  if not html then return nil, err end
  local m = json_at(rsc(html), '"manga":{')
  if type(m) ~= "table" then return nil, "reimanga: no manga payload for " .. slugid end
  return m
end

local function html_text(s)
  return (host.text.strip_html(tostring(s or "")):gsub("%s+", " "))
end

local M = {}

function M.search(p)
  local q = tostring(p.title or p.query or p.q or "")
  local page = math.max(1, tonumber(p.page) or 1)
  local body, err = get(BASE .. "/api/manga/search/advanced?title=" .. host.url_encode(q) ..
                           "&page=" .. page .. "&limit=24")
  if not body then return { ok = false, error = err } end
  local ok, d = pcall(json.decode, body)
  if not ok or type(d) ~= "table" then return { ok = false, error = "reimanga: bad search json" } end
  local items = {}
  for _, it in ipairs(type(d.data) == "table" and d.data or {}) do
    local mid = tonumber(it.id)
    if mid and it.name_url then
      items[#items + 1] = {
        id = it.name_url .. "-" .. intstr(mid),
        name = html_text(it.title),
        cover = cover_url(mid),
      }
    end
  end
  local pages = tonumber(type(d.pagination) == "table" and d.pagination.totalPages) or 1
  return { ok = true, data = { items = items, total = #items, pages = pages, page = page } }
end

function M.detail(p)
  local slugid = tostring(p.id or "")
  local slug, mid = split_slug(slugid)
  if not slug then return { ok = false, error = "reimanga: bad id " .. slugid } end
  local m, err = detail_of(slugid)
  if not m then return { ok = false, error = err } end
  local tags, seen = {}, {}
  local function add(t)
    if type(t) == "table" and t.name and not seen[t.name] then
      seen[t.name] = true
      tags[#tags + 1] = t.name
    end
  end
  for _, t in ipairs(m.genres or {}) do add(t) end
  for _, t in ipairs(m.tags or {}) do add(t) end
  local authors, artists = {}, {}
  for _, a in ipairs(m.authors or {}) do
    local name = html_text(a.name)
    if name ~= "" then
      local list = tonumber(a.type) == 1 and artists or authors
      list[#list + 1] = name
    end
  end
  local created = m.created_at
  return { ok = true, data = {
    id = slugid,
    name = html_text(m.title),
    alt_name = html_text(m.alt_title),
    description = html_text(m.description),
    cover = cover_url(mid),
    -- `completed` is the only completion bit the site publishes; `status` is a
    -- publication enum (same value for ongoing and finished runs), so it is not
    -- a status. Host normalizes whatever word reaches it.
    status = tonumber(m.completed) == 1 and "completed" or "",
    tags = tags,
    authors = authors,
    artists = artists,
    release_at = tonumber(host.text.date_epoch(created)) or 0,
    url = BASE .. "/manga/" .. slugid,
  } }
end

function M.chapters(p)
  local slugid = tostring(p.id or "")
  local slug = split_slug(slugid)
  if not slug then return { ok = false, error = "reimanga: bad id " .. slugid } end
  local html, err = get(BASE .. "/manga/" .. slugid)
  if not html then return { ok = false, error = err } end
  local list = json_at(rsc(html), '"chapters":[')
  if type(list) ~= "table" then return { ok = false, error = "reimanga: no chapter list" } end
  local out, seen = {}, {}
  for _, c in ipairs(list) do
    local cid = tonumber(c.id)
    if cid then
      local num = tonumber(c.chapter_number) or tonumber(tostring(c.name or ""):match("[%d%.]+")) or 0
      if not seen[num] then -- second release of a number is unreachable by the host router
        seen[num] = true
        out[#out + 1] = {
          id = slugid .. ":" .. intstr(cid),
          number = num,
          title = html_text(c.name) ~= "" and html_text(c.name) or ("Chapter " .. tostring(num)),
          release_at = tonumber(host.text.date_epoch(c.created_at)) or 0,
          pages = tonumber(c.page_count) or 0,
        }
      end
    end
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

function M.pages(p)
  local slugid, cid = tostring(p.id or ""):match("^(.-):(%d+)$")
  if not slugid then return { ok = false, error = "reimanga: chapter id must be <slug>-<id>:<chapterId>" } end
  local chap_html, err = get(BASE .. "/manga/" .. slugid .. "/" .. cid)
  if not chap_html then return { ok = false, error = err } end
  local nonce = rsc(chap_html):match('"readerNonce":"([^"]+)"')
  if not nonce then return { ok = false, error = "reimanga: no reader nonce (login-only chapter?)" } end
  local ticket = host.http.post_json(BASE .. "/api/reader/ticket",
                                     json.encode({ chapterId = tonumber(cid), nonce = nonce }),
                                     { ["content-type"] = "application/json" })
  local reader_url = type(ticket) == "table" and ticket.url or nil
  if type(reader_url) ~= "string" then
    return { ok = false, error = "reimanga: ticket refused (nonce invalid or expired)" }
  end
  local reader_html, rerr = get(reader_url)
  if not reader_html then return { ok = false, error = rerr } end
  local r = rsc(reader_html)
  local pack = json_at(r, '"pack":{')
  local out = {}
  if type(pack) == "table" and type(pack.urls) == "table" and type(pack.urls[1]) == "string" then
    local off = 0
    for _, e in ipairs(type(pack.index) == "table" and pack.index.p or {}) do
      local size = tonumber(type(e) == "table" and e[1])
      if size and size > 0 then
        size = math.floor(size)
        out[#out + 1] = pack.urls[1] .. "#bytes=" .. intstr(off) .. "-" .. intstr(off + size - 1)
        off = off + size
      end
    end
  else -- unpacked chapters still carry per-page urls
    for _, im in ipairs(json_at(r, '"images":') or {}) do
      local u = type(im) == "table" and im.image_url or nil
      if type(u) == "string" and u ~= "" then out[#out + 1] = u end
    end
  end
  if #out == 0 then return { ok = false, error = "reimanga: no pages for chapter " .. cid } end
  return { ok = true, data = out }
end

function M.genres()
  local body, err = get(BASE .. "/api/genres")
  if not body then return { ok = false, error = err } end
  local ok, d = pcall(json.decode, body)
  if not ok or type(d) ~= "table" then return { ok = false, error = "reimanga: bad genres json" } end
  local out = {}
  for _, g in ipairs(d) do
    local name = type(g) == "table" and html_text(g.name) or ""
    if name ~= "" then out[#out + 1] = name end -- ABI genres[] is a string
  end
  return { ok = true, data = out }
end

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "reimanga: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
