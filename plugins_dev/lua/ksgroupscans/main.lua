-- ksgroupscans.com -- Madara (chapterMode=MangaAjax): admin-ajax search,
-- <manga>/ajax/chapters/, chapter page wp-manga-chapter-img (?style=list).
local SITE = "https://ksgroupscans.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"

local function unescape(s)
  if not s then return "" end
  s = s:gsub("&#(%d+);", function(n) local c = tonumber(n); if c and c < 256 then return string.char(c) end return "" end)
  s = s:gsub("&(%a+);", { amp = "&", lt = "<", gt = ">", quot = '"', apos = "'", nbsp = " " })
  return s
end

local function clean(s)
  if not s then return "" end
  s = s:gsub("<[^>]*>", " ")
  s = unescape(s)
  s = s:gsub("%s+", " ")
  return s:match("^[%s]*(.-)[%s]*$") or ""
end

local function abs(u)
  if not u or u == "" then return "" end
  if u:find("^https?://") then return u end
  if u:sub(1, 2) == "//" then return "https:" .. u end
  return SITE .. (u:sub(1, 1) == "/" and u or "/" .. u)
end

-- last path segment, trailing slash trimmed, query/fragment dropped
local function slug_of(raw)
  local p = tostring(raw or "")
    :gsub("[%?#].*$", "")
    :gsub("/+$", "")
  return p:match("([^/]+)/$") or p:match("([^/]+)$") or ""
end

-- lazy-img aware: attribute order matters (data-src beats src)
local function img_url_of(tag)
  if not tag then return "" end
  for _, name in ipairs({ "data%-src", "data%-lazy%-src", "data%-cfsrc", "data%-manga%-src", "src" }) do
    local v = tag:match('%s' .. name .. '=%s*"([^"]+)"') or tag:match("%s" .. name .. "=%s*'([^']+)'")
    if v and v ~= "" then return (v:gsub("^%s+", ""):gsub("%s+$", "")) end
  end
  return ""
end

local function chapter_num(label)
  return tonumber((label or ""):match("(%d+%.?%d*)")) or 0
end

local function normalize_status(raw)
  local l = (raw or ""):lower()
  if l:find("ongoing") or l:find("on going") or l:find("updating") then return "Ongoing" end
  if l:find("complete") then return "Completed" end
  if l:find("hiatus") or l:find("hold") or l:find("pause") then return "Hiatus" end
  if l:find("cancel") then return "Cancelled" end
  return ""
end

local function form_encode(s)
  return (tostring(s or ""):gsub("[^%w%-_%.~]", function(c)
    if c == " " then return "+" end
    return string.format("%%%02X", string.byte(c))
  end))
end

local function get(u)
  local body, err = host.http.fetch_body(u, { user_agent = UA, timeout_ms = 30000 })
  if not body or #body == 0 then return nil, "ksgroupscans: fetch failed " .. tostring(err) end
  return body
end

local function post(u, form)
  local body = {}
  for i, kv in ipairs(form) do body[i] = form_encode(kv[1]) .. "=" .. form_encode(kv[2]) end
  local res, err = host.http.fetch_body(u, {
    method = "POST",
    body = table.concat(body, "&"),
    headers = { ["Content-Type"] = "application/x-www-form-urlencoded", ["X-Requested-With"] = "XMLHttpRequest" },
    timeout_ms = 30000,
  })
  if not res or #res == 0 then return nil, "ksgroupscans: fetch failed " .. tostring(err) end
  return res
end

local M = {}

-- split listing on card marker; read each card's own href/title/cover
local function parse_cards(body)
  local items, seen = {}, {}
  local pos = 1
  while true do
    local start = body:find('class="page%-item%-detail', pos)
    if not start then break end
    local stop = body:find('class="page%-item%-detail', start + 1) or (#body + 1)
    local seg = body:sub(start, stop - 1)
    pos = stop
    local href = seg:match('href="([^"]+)"') or ""
    local slug = slug_of(href)
    if slug ~= "" and not seen[slug] then
      seen[slug] = true
      local title_block = seg:match('class="post%-title[^"]*">(.-)</div>') or ""
      local title = clean(title_block:match("<h[1-6][^>]*>(.-)</h[1-6]>") or "")
      if title == "" then title = slug:gsub("%-", " ") end
      local img = seg:match("<img[^>]*>") or ""
      items[#items + 1] = { id = slug, name = title, cover = abs(img_url_of(img)) }
    end
  end
  return items
end

function M.search(p)
  local q = tostring(p.title or p.query or p.q or "")
  local page = tonumber(p.page) or 1
  if page < 1 then page = 1 end
  local form = {
    { "action", "madara_load_more" },
    { "page", tostring(page - 1) },
    { "template", "madara-core/content/content-archive" },
    { "vars[paged]", "1" },
    { "vars[template]", "archive" },
    { "vars[posts_per_page]", "25" },
    { "vars[post_type]", "wp-manga" },
    { "vars[post_status]", "publish" },
    { "vars[manga_archives_item_layout]", "big_thumbnail" },
  }
  if q ~= "" then
    form[#form + 1] = { "vars[s]", q }
  else
    form[#form + 1] = { "vars[orderby]", "meta_value_num" }
    form[#form + 1] = { "vars[meta_key]", "_wp_manga_views" }
    form[#form + 1] = { "vars[order]", "DESC" }
  end
  local body, err = post(SITE .. "/wp-admin/admin-ajax.php", form)
  if not body then return { ok = false, error = err } end
  local items = parse_cards(body)
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end

function M.detail(p)
  local id = tostring(p.id or "")
  if id == "" then return { ok = false, error = "ksgroupscans: empty id" } end
  local body, err = get(SITE .. "/manga/" .. id .. "/")
  if not body then return { ok = false, error = err } end
  local title_block = body:match('class="post%-title[^"]*">(.-)</div>') or ""
  local title = clean(title_block:match("<h[1-6][^>]*>(.-)</h[1-6]>") or "")
  local cover = abs(img_url_of(body:match('class="summary%_image".-</a>') or ""))
  local author = clean(body:match('class="author%-content">(.-)</div>'))
  local desc = clean(body:match('class="summary%_content[^"]*">(.-)<span%s+class="[^"]*content%-readmore')
    or body:match('class="summary%_content[^"]*">(.-)</div>'))
  local st = body:match("Status%s*</h5>.-class=\"summary%-content\">%s*([^<]+)") or ""
  local genres = {}
    local gblock = body:match('class="genres%-content">(.-)</div>') or ""
    for name in gblock:gmatch("<a[^>]*>([^<]+)</a>") do
      local n = clean(name)
      if n ~= "" then genres[#genres + 1] = n end
    end
  return { ok = true, data = {
    id = id,
    name = title ~= "" and title or id:gsub("%-", " "),
    cover = cover,
    status = normalize_status(st),
    tags = genres,
    authors = author ~= "" and { author } or {},
    artists = {},
    description = desc,
    url = SITE .. "/manga/" .. id .. "/",
  } }
end

function M.chapters(p)
  local id = tostring(p.id or "")
  if id == "" then return { ok = true, data = {} } end
  local body, err = post(SITE .. "/manga/" .. id .. "/ajax/chapters/", {})
  if not body then return { ok = false, error = err } end
  local out, seen = {}, {}
  for inner in body:gmatch('<li[^>]*class="wp%-manga%-chapter[^"]*"[^>]*>(.-)</li>') do
    local href = inner:match('href="([^"]+)"') or ""
    local cslug = slug_of(href)
    if cslug ~= "" and not seen[cslug] then
      seen[cslug] = true
      local label = clean(inner:match("<a[^>]*>(.-)</a>") or "")
      out[#out + 1] = {
        id = id .. ":" .. cslug,
        manga_id = id,
        number = chapter_num(label),
        title = label,
        url = abs(href),
      }
    end
  end
  table.sort(out, function(a, b) return a.number > b.number end)
  return { ok = true, data = out }
end

function M.pages(p)
  local cid = tostring(p.id or p.chapter_id or "")
  local slug, cslug = cid:match("^([^:]+):(.+)$")
  if not slug or slug == "" or cslug == "" then return { ok = false, error = "ksgroupscans: bad chapter id" } end
  local base = SITE .. "/manga/" .. slug .. "/" .. cslug .. "/"
  local body, err = get(base)
  if not body then return { ok = false, error = err } end
  -- paged reader default: re-fetch list layout for real <img> tags
  if body:find('id="single%-pager"') then
    local list_body = get(base .. "?style=list")
    if list_body then body = list_body end
  end
  local out = {}
  for tag in body:gmatch("<img[^>]*>") do
    if tag:find("wp%-manga%-chapter%-img") then
      local src = img_url_of(tag)
      if src ~= "" then out[#out + 1] = abs(src) end
    end
  end
  if #out == 0 then return { ok = false, error = "ksgroupscans: no pages for " .. cid } end
  return { ok = true, data = out }
end

function M.genres()
  local body, err = get(SITE .. "/manga/")
  if not body then return { ok = false, error = err } end
  local out, seen = {}, {}
  for href, name in body:gmatch('<a[^>]*href="([^]-]*/manga%-genre/[^]-]/?)"[^>]*>([^<]-)</a>') do
    local gslug = href:match("manga%-genre/([^/]+)")
    local n = clean(name)
    if gslug and gslug ~= "" and n ~= "" and not seen[gslug] then
      seen[gslug] = true
      out[#out + 1] = { name = n, slug = gslug }
    end
  end
  return { ok = true, data = out }
end

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "ksgroupscans: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
