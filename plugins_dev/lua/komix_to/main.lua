-- komix.to -- Next.js JSON API + embedded-JSON scrapes.
local SITE = "https://komix.to"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local PER_PAGE = 60
local MAXPAGES = 1 -- ponytail: single 60-row page; site TTFB is ~60-90s, deeper browse costs one fetch/page

local function get(u, accept)
  local body, err = host.http.fetch_body(u, { user_agent = UA, accept = accept, timeout_ms = 120000 })
  if not body or #body == 0 then return nil, "komix_to: fetch failed " .. tostring(err) end
  return body
end

local function abs(u)
  if not u or u == "" then return "" end
  if u:find("^https?://") then return u end
  if u:sub(1, 2) == "//" then return "https:" .. u end
  return SITE .. (u:sub(1, 1) == "/" and u or "/" .. u)
end

local function humanize(s)
  return (s:gsub("%a+", function(w) return w:sub(1, 1):upper() .. w:sub(2) end))
end

local function epoch(s)
  if not s or s == "" then return 0 end
  local ok, r = pcall(host.text.date_epoch, s)
  return (ok and tonumber(r)) or 0
end

local M = {}

function M.search(p)
  local q = tostring(p.title or p.query or p.q or "")
  if q == "" then return { ok = false, error = "komix_to: empty query" } end
  local items, total, seen = {}, nil, {}
  for page = 1, MAXPAGES do
    local body, err = get(SITE .. "/api/page-data/browse?q=" .. host.url_encode(q) .. "&page=" .. page, "application/json")
    if not body then
      if page == 1 then return { ok = false, error = err } end
      break
    end
    local ok, resp = pcall(json.decode, body)
    if not ok or type(resp) ~= "table" or type(resp.results) ~= "table" then break end
    if total == nil then total = tonumber(resp.totalCount) or -1 end
    local added = 0
    for _, it in ipairs(resp.results) do
      local slug = type(it) == "table" and it.slug or nil
      if slug and slug ~= "" and not seen[slug] then
        seen[slug] = true
        items[#items + 1] = {
          id = slug,
          name = it.title or slug,
          cover = abs(it.cover_image),
          status = host.text.normalize_status(it.status or ""),
        }
        added = added + 1
      end
    end
    if added == 0 or (total and #items >= total) then break end
  end
  local t = total or #items
  return { ok = true, data = { items = items, total = t, pages = math.ceil(t / PER_PAGE) } }
end

function M.detail(p)
  local id = tostring(p.id or "")
  local body, err = get(SITE .. "/title/" .. host.url_encode(id))
  if not body then return { ok = false, error = err } end
  local title = body:match('og:title" content="([^"]+)"') or humanize(id)
  title = title:gsub("%s*|%s*Komix%s*$", ""):gsub("%s*-%s*Read Free Online%s*$", "")
  local tags, seen = {}, {}
  for g in body:gmatch('href="/genres/([%w-]+)"') do
    local name = humanize(g)
    if not seen[name] then seen[name] = true; tags[#tags + 1] = name end
  end
  return { ok = true, data = {
    id = id,
    name = host.text.clean and host.text.clean(title) or title,
    cover = abs(body:match('og:image" content="([^"]+)"')),
    status = "",
    tags = tags,
    release_at = 0,
    description = host.text.unescape(body:match('og:description" content="([^"]+)"') or ""),
    authors = {}, artists = {},
    url = SITE .. "/title/" .. id,
  } }
end

-- embedded JSON is escaped on the page: \"chapters\":[...]
local function embedded_array(body, key)
  local un = body:gsub('\\"', '"')
  local a = un:find('"' .. key .. '":%[')
  if not a then return nil end
  local b = un:find("]", a, true)
  if not b then return nil end
  local ok, arr = pcall(json.decode, "[" .. un:sub(a + #key + 4, b - 1) .. "]")
  if ok and type(arr) == "table" then return arr end
  return nil
end

function M.chapters(p)
  local id = tostring(p.id or "")
  if id == "" then return { ok = true, data = {} } end
  local body, err = get(SITE .. "/title/" .. host.url_encode(id))
  if not body then return { ok = false, error = err } end
  local arr = embedded_array(body, "chapters") or {}
  local out = {}
  for _, c in ipairs(arr) do
    local num = tonumber(c.chapter_number) or 0
    out[#out + 1] = {
      id = id .. ":" .. string.format("%g", num),
      number = num,
      title = c.title or "",
      release_at = epoch(c.created_at),
    }
  end
  table.sort(out, function(a, b) return a.number > b.number end)
  return { ok = true, data = out }
end

function M.pages(p)
  local id = tostring(p.id or "")
  local slug, num = id:match("^([^:]+):(.+)$")
  if not slug then return { ok = false, error = "komix_to: bad chapter id" } end
  local body, err = get(SITE .. "/title/" .. host.url_encode(slug) .. "/chapter/" .. host.url_encode(num))
  if not body then return { ok = false, error = err } end
  local arr = embedded_array(body:gsub('\\"', '"'), "pages") or {}
  local out = {}
  for _, pg in ipairs(arr) do
    local u = pg.image_url or ""
    if u == "" and pg.enc then u = SITE .. "/api/images?t=" .. pg.enc end
    if u ~= "" then out[#out + 1] = abs(u) end
  end
  if #out == 0 then return { ok = false, error = "komix_to: no pages for " .. id } end
  return { ok = true, data = out }
end

function M.genres()
  local body, err = get(SITE .. "/genres")
  if not body then return { ok = false, error = err } end
  local out, seen = {}, {}
  for g in body:gmatch('href="/genres/([%w-]+)"') do
    local name = humanize(g)
    if not seen[name] then seen[name] = true; out[#out + 1] = name end
  end
  return { ok = true, data = out }
end

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "komix_to: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
