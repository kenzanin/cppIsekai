-- kunmanga.online -- Madara-like with JSON search/chapters API, HTML the rest.
local SITE = "https://www.kunmanga.online"
local CDN = "https://cdn.zinmanga1.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local MAXCHPAGES = 40 -- ponytail: 2000-chapter ceiling; paginate further if needed

local function unescape(s)
  if not s then return "" end
  s = s:gsub("&#(%d+);", function(n) local c = tonumber(n); if c and c < 256 then return string.char(c) end return "" end)
  return (s:gsub("&(%a+);", { amp = "&", lt = "<", gt = ">", quot = '"', apos = "'", nbsp = " " }))
end

local function strip(s)
  return (tostring(s or ""):gsub("<[^>]*>", ""):gsub("%s+", " "):gsub("^[%s]*(.-)[%s]*$", "%1"))
end

-- covers live on the CDN; the API emits "//thumb/x", "/thumb/x", "thumb/x"
local function cover_url(raw)
  local u = tostring(raw or ""):gsub("^%s+", ""):gsub("%s+$", "")
  if u == "" then return "" end
  local at = u:find("thumb/", 1, true)
  if at then return CDN .. "/" .. u:sub(at) end
  if u:find("^https?://") then return u end
  if u:sub(1, 2) == "//" then return "https:" .. u end
  return SITE .. (u:sub(1, 1) == "/" and u or "/" .. u)
end

local function dashes_to_spaces(s) return (s:gsub("%-", " ")) end

local function split_kinds(kind)
  local out = {}
  for k in tostring(kind or ""):gmatch("[^,]+") do
    k = k:gsub("^%s+", ""):gsub("%s+$", "")
    if k ~= "" then out[#out + 1] = k end
  end
  return out
end

local function normalize_status(raw)
  local l = (raw or ""):lower()
  if l:find("ongoing") or l:find("on going") or l:find("updating") then return "Ongoing" end
  if l:find("complete") then return "Completed" end
  if l:find("hiatus") or l:find("hold") or l:find("pause") then return "Hiatus" end
  if l:find("cancel") then return "Cancelled" end
  return ""
end

local function json_headers()
  return { Accept = "application/json", Referer = SITE .. "/" }
end

local function get_json(u)
  local body, err = host.http.fetch_body(u, { user_agent = UA, headers = json_headers(), timeout_ms = 30000 })
  if not body or #body == 0 then return nil, "kunmanga_online: fetch failed " .. tostring(err) end
  local ok, resp = pcall(json.decode, body)
  if not ok or type(resp) ~= "table" then return nil, "kunmanga_online: bad json" end
  return resp
end

local function get_html(u)
  local body, err = host.http.fetch_body(u, { user_agent = UA, timeout_ms = 30000 })
  if not body or #body == 0 then return nil, "kunmanga_online: fetch failed " .. tostring(err) end
  return body
end

local M = {}

function M.search(p)
  local q = tostring(p.title or p.query or p.q or "")
  local page = tonumber(p.page) or 1
  if page < 1 then page = 1 end
  local genres = p.genres or {}
  if type(genres) ~= "table" then genres = {} end
  if q == "" and #genres == 0 then return { ok = true, data = { items = {}, total = 0, pages = 1 } } end
  -- ponytail: genre-only search takes the first genre, like the C++ port
  if q == "" then
    local slug = tostring(genres[1]):lower():gsub("[^%w%-]", "%-")
    local u = SITE .. "/manga-genre/" .. host.url_encode(slug)
    if page > 1 then u = u .. "/page/" .. page end
    local body, err = get_html(u)
    if not body then return { ok = false, error = err } end
    local items = {}
    for card in body:gmatch('<div class="page%-item%-detail[^>]*>(.-)</div>%s*</div>%s*</div>') do
      local id = card:match('href="https?://www%.kunmanga%.online/manga/([^/"%>%s]+)') or ""
      if id ~= "" then
        local title = card:match('title="Read ([^"]+?) Manga Online') or ""
        items[#items + 1] = {
          id = id,
          name = title ~= "" and unescape(title) or dashes_to_spaces(id),
          cover = card:match('data%-src="(https?://[^"]+%.webp)"') or "",
          status = "",
        }
      end
      if #items >= 60 then break end
    end
    return { ok = true, data = { items = items, total = #items, pages = 1 } }
  end

  local resp, err = get_json(SITE .. "/manga/searching?title=" .. host.url_encode(q))
  if not resp then return { ok = false, error = err } end
  if resp.success ~= true or type(resp.data) ~= "table" then
    return { ok = true, data = { items = {}, total = 0, pages = 1 } }
  end
  local items = {}
  for _, it in ipairs(resp.data) do
    if type(it) == "table" and it.slug then
      local kinds = type(it.kind) == "string" and split_kinds(it.kind) or {}
      items[#items + 1] = {
        id = it.slug,
        name = it.name or it.slug,
        cover = cover_url(it.image_original),
        status = normalize_status(it.status or ""),
        tags = #kinds > 0 and kinds or nil,
        author = it.author or "",
      }
    end
  end
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end

function M.detail(p)
  local id = tostring(p.id or "")
  if id == "" then return { ok = false, error = "kunmanga_online: empty id" } end
  local body, err = get_html(SITE .. "/manga/" .. host.url_encode(id))
  if not body then return { ok = false, error = err } end
  local title = strip(body:match("<h1[^>]*>(.-)</h1>"))
  if title == "" then title = dashes_to_spaces(id) end
  local desc = strip(body:match('summary__content[^>]*>(.-)</div>'))
  local status = body:match('>Status</h5>.-class="summary%-content">%s*([^<]+)') or ""
  local tags = {}
  local gblock = body:match('genres%-content[^>]*>(.-)</div>') or ""
  for gslug, gname in gblock:gmatch('manga%-genre/([a-z0-9%-]+)">([^<]+)') do
    local n = unescape(gname):gsub("^%s+", ""):gsub("%s+$", "")
    if n ~= "" then tags[#tags + 1] = n end
  end
  return { ok = true, data = {
    id = id,
    name = title,
    cover = body:match('og:image"%s*content="([^"]+)"') or "",
    status = normalize_status(status),
    tags = tags,
    authors = {},
    artists = {},
    description = unescape(desc),
    url = SITE .. "/manga/" .. id,
  } }
end

function M.chapters(p)
  local id = tostring(p.id or "")
  if id == "" then return { ok = true, data = {} } end
  local out = {}
  for page = 1, MAXCHPAGES do
    local resp, err = get_json(SITE .. "/api/comics/" .. host.url_encode(id) ..
      "/chapters?page=" .. page .. "&per_page=50&order=desc")
    if not resp then
      if page == 1 then return { ok = false, error = err } end
      break
    end
    if resp.success ~= true or type(resp.data) ~= "table" then break end
    local d = resp.data
    if type(d.chapters) == "table" then
      for _, c in ipairs(d.chapters) do
        if type(c) == "table" and c.chapter_slug then
          out[#out + 1] = {
            id = id .. ":" .. c.chapter_slug,
            manga_id = id,
            number = tonumber(c.chapter_num) or 0,
            title = c.chapter_name or "",
            release_at = host.text.date_epoch and host.text.date_epoch(c.updated_at or "") or 0,
            url = SITE .. "/manga/" .. id .. "/" .. c.chapter_slug,
          }
        end
      end
    end
    local cur, last = tonumber(d.current_page) or 0, tonumber(d.last_page) or 0
    if cur >= last or last == 0 then break end
  end
  return { ok = true, data = out }
end

function M.pages(p)
  local cid = tostring(p.id or p.chapter_id or "")
  local slug, cslug = cid:match("^([^:]+):(.+)$")
  if not slug or slug == "" or cslug == "" then return { ok = false, error = "kunmanga_online: bad chapter id" } end
  -- no trailing slash: the site 301s slash -> slashless and the hop is wasted
  local body, err = get_html(SITE .. "/manga/" .. host.url_encode(slug) .. "/" .. host.url_encode(cslug))
  if not body then return { ok = false, error = err } end
  local out, seen = {}, {}
  for u in body:gmatch("data%-src=['\"](https?://[^'\"]+%.%w+)['\"]") do
    if not u:find("/thumb/", 1, true) and not seen[u] then
      seen[u] = true
      out[#out + 1] = u
    end
  end
  if #out == 0 then return { ok = false, error = "kunmanga_online: no pages for " .. cid } end
  return { ok = true, data = out }
end

function M.genres()
  local body, err = get_html(SITE .. "/manga-genre/action")
  if not body then return { ok = false, error = err } end
  local out, seen = {}, {}
  for _, gname in body:gmatch("manga%-genre/([a-z0-9%-]+)\">([^<]+)") do
    local n = unescape(gname):gsub("^%s+", ""):gsub("%s+$", "")
    if n ~= "" and not seen[n] then
      seen[n] = true
      out[#out + 1] = { name = n, slug = n }
    end
  end
  if #out == 0 then out = { "Action", "Adventure", "Comedy", "Drama", "Fantasy", "Isekai", "Romance" } end
  for i, n in ipairs(out) do if type(n) == "string" then out[i] = { name = n, slug = n } end end
  return { ok = true, data = out }
end

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "kunmanga_online: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
