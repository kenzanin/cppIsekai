-- manga-doom.com: Yii2 SSR. Search and category listings are plain GET HTML
-- with a pager; detail/chapters are one page; a chapter's pages come from the
-- "/<slug>/<chapter>/all-pages" view in a single request.
--
-- Two traps:
--  * cover thumbnails live at /pictures/<id>/<file>, but the origin refuses two
--    families of them (numeric names like "1567677244.jpg", and the pre-2020
--    batch with a small id) with 400 after a redirect; the s16 CDN host serves
--    those, and refuses some of the descriptive ones. The site's own grid is
--    broken for the refused half (its <img> carries the origin URL), so
--    cover_url picks the host per family.
--  * the advanced-search form ignores every genre parameter it advertises;
--    filtering by genre is only reachable as /category/<slug>/<n>.
local BASE = "https://manga-doom.com"
local CDN = "https://9giiu0g54k8c.redirectto.cc/s16/manga/"
local SEARCH_PAGE = 12 -- /advanced-search rows per page
local CAT_PAGE = 20    -- /category/<slug>/<n> rows per page

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

local function fetch_body(url)
  local body, err = host.http.fetch_body(url, { headers = { Referer = BASE .. "/" } })
  if not body then
    return nil, err or "manga-doom: fetch failed"
  end
  return body
end

-- One listing row: cover anchor, then the title block, then Status.
-- host.re2 is RE2: `.` is any char (dotall via (?s)) and `\s` is whitespace.
-- Lua-pattern escapes (%- %. %s) are NOT valid here and match nothing.
local ROW = [[(?s)<a href="https://manga-doom[.]com/([^"/]+)" title="[^"]*">\s*]] ..
            [[<img src="([^"]+)"[^>]*class="img-responsive mobile-img">]] ..
            [[.*?<dt class="manga-title">\s*<a href="[^"]*"[^>]*>([^<]+)</a>]] ..
            [[.*?<dt>Status:</dt>\s*<dd>([^<]*)</dd>]]

-- The origin answers 400 for two families of covers: numeric file names, and
-- every record with a small /pictures/<id> (the pre-2020 batch, which the CDN
-- still holds). Measured over 216 live covers: this split picks a serving host
-- for 93%; the rest are names where both hosts disagree per request.
-- ponytail: heuristic, not a probe -- one extra HEAD per cover would double
-- the cover traffic. Upgrade if a title's thumbnail comes back blank.
local function cover_url(origin_url)
  local pid, file = tostring(origin_url or ""):match("/pictures/(%d+)/([^/?#]+)$")
  if not pid then
    return tostring(origin_url or "")
  end
  if tonumber(pid) < 1200 or file:match("^%d") then
    return CDN .. pid .. "/" .. file
  end
  return tostring(origin_url)
end

-- The pager shows a sliding window of at most 5 page numbers, so the largest
-- number on it is a lower bound on the site's last page (exact once "next" is
-- disabled). Walking forward self-corrects it.
local function last_page_of(body)
  local nav = host.re2.capture([[(?s)<nav class="centered-numbering-pagination">(.*?)</nav>]], body)
  if not nav then
    return 0
  end
  local max = 0
  for m in nav:gmatch('data%-page="%d+">(%d+)</a>') do
    max = math.max(max, tonumber(m) or 0)
  end
  return max
end

local function rows_of(body)
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(ROW, body)) do
    local slug, cover, title, status = m[2], m[3], clean(m[4]), clean(m[5])
    if slug and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = {
        id = slug,
        name = title,
        cover = cover_url(cover),
        status = host.text.normalize_status(status),
        url = BASE .. "/" .. slug,
      }
    end
  end
  return items
end

-- The host asks for a (page, limit) window of PAGE=12 rows, while the site
-- pages at 12 (search) and 20 (category) rows, and its search pages overlap by
-- a row. So: walk the site pages that cover the window, dedupe by slug across
-- them (that is the virtual list the host pages through), then slice.
local function site_url(kind, site_page, q, gslug)
  if kind == "search" then
    return BASE .. "/advanced-search?term=" .. host.url_encode(q) .. "&page=" .. site_page
  end
  return BASE .. "/category/" .. gslug .. "/" .. site_page
end

local function listing(kind, q, gslug, page, limit)
  local size = kind == "search" and SEARCH_PAGE or CAT_PAGE
  local offset = (page - 1) * limit
  local site_page = math.floor(offset / size) + 1
  local start = offset - (site_page - 1) * size

  -- The anchor page carries the pager, so an out-of-range request is settled
  -- before anything is sliced: report the empty page and the real total.
  local anchor, err = fetch_body(site_url(kind, site_page, q, gslug))
  if not anchor then
    return { ok = false, error = err }
  end
  local last_page = last_page_of(anchor)
  if last_page > 0 and site_page > last_page then
    local tail = fetch_body(site_url(kind, last_page, q, gslug))
    local total = (last_page - 1) * size + (tail and #rows_of(tail) or 0)
    return { ok = true, data = { items = {}, pages = math.ceil(total / limit), total = total } }
  end

  local rows = rows_of(anchor)
  local seen = {}
  for _, item in ipairs(rows) do
    seen[item.id] = true
  end
  local walked_to_end = last_page > 0 and site_page >= last_page
  local next_page = site_page + 1
  while #rows < start + limit and not walked_to_end do
    if last_page > 0 and next_page > last_page then
      walked_to_end = true
      break
    end
    local body, ferr = fetch_body(site_url(kind, next_page, q, gslug))
    if not body then
      return { ok = false, error = ferr }
    end
    for _, item in ipairs(rows_of(body)) do
      if not seen[item.id] then
        seen[item.id] = true
        rows[#rows + 1] = item
      end
    end
    last_page = math.max(last_page, last_page_of(body))
    next_page = next_page + 1
  end

  local items = {}
  for i = start + 1, math.min(#rows, start + limit) do
    items[#items + 1] = rows[i]
  end
  -- total is only reported when the walk reached the site's last page; until
  -- then the pager window (5 numbers) only bounds the page count, so a made-up
  -- total would disagree with it.
  local total, pages
  if walked_to_end then
    total = (site_page - 1) * size + #rows
    pages = math.ceil(total / limit)
  elseif last_page > 0 then
    pages = math.ceil(last_page * size / limit)
  end
  return { ok = true, data = { items = items, pages = pages, total = total } }
end

-- ── genres ─────────────────────────────────────────────────────────────────
-- /all-genres is the site's own taxonomy: 35 <li> rows, slug + label.
local GENRE_SLUGS, GENRE_NAMES

local function genre_table()
  if GENRE_SLUGS then
    return GENRE_SLUGS
  end
  local body, err = fetch_body(BASE .. "/all-genres")
  if not body then
    return nil, err
  end
  local slugs, names = {}, {}
  for _, m in ipairs(host.re2.find_all([[<li><a href="https://manga-doom[.]com/category/([^"]+)">\s*([^<]+)</a>]], body)) do
    local slug, label = m[2], clean(m[3])
    if slug and label ~= "" then
      slugs[label:lower()] = slug
      names[#names + 1] = label
    end
  end
  if #names == 0 then
    return nil, "manga-doom: no genre list"
  end
  GENRE_SLUGS, GENRE_NAMES = slugs, names
  return slugs
end

-- "Action,Fantasy" -> category slugs, in the order asked.
local function genre_slugs(raw)
  if type(raw) == "table" then
    raw = table.concat(raw, ",")
  end
  raw = tostring(raw or "")
  if raw == "" then
    return {}
  end
  local slugs = genre_table()
  if not slugs then
    return {}
  end
  local out = {}
  for name in raw:gmatch("[^,]+") do
    local slug = slugs[trim(name):lower()]
    if slug then
      out[#out + 1] = slug
    end
  end
  return out
end

-- ── search ─────────────────────────────────────────────────────────────────
local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  local limit = math.max(1, tonumber(params.limit) or SEARCH_PAGE)
  -- ponytail: the site's search form drops every genre param it advertises, so
  -- a genre-only query rides the category listing and a keyword query ignores
  -- the chips. Combining the two is not offered by the site.
  if q == "" then
    local slugs = genre_slugs(params.tags or params.genres)
    if #slugs > 0 then
      return listing("category", "", slugs[1], page, limit)
    end
    return { ok = false, error = "manga-doom: search needs a term or a genre" }
  end
  return listing("search", q, nil, page, limit)
end

-- ── detail ─────────────────────────────────────────────────────────────────
local function names_of(fragment)
  local out, seen = {}, {}
  for _, name in ipairs(host.re2.find_all([[<a href="[^"]*">([^<]+)</a>]], fragment)) do
    local v = clean(name[2])
    if v ~= "" and v ~= "-" and not seen[v] then
      seen[v] = true
      out[#out + 1] = v
    end
  end
  return out
end

local function dd_after(body, label)
  return host.re2.capture([[(?s)<dt>]] .. label .. [[:</dt>\s*<dd>(.*?)</dd>]], body) or ""
end

local function detail(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "manga-doom: missing id" }
  end
  local body, err = fetch_body(BASE .. "/" .. slug)
  if not body then
    return { ok = false, error = err }
  end
  local cover = host.re2.capture([[<img src="([^"]+)"[^>]*class="img-responsive mobile-img"]], body)
      or host.re2.capture([[<meta property="og:image" content="([^"]+)"]], body)
      or ""
  local tags = {}
  for _, t in ipairs(host.re2.find_all([[<a href="[^"]*/category/[^"]*"[^>]*>([^<]+)</a>]], dd_after(body, "Categories"))) do
    tags[#tags + 1] = clean(t[2])
  end
  return {
    ok = true,
    data = {
      id = slug,
      name = clean(host.re2.capture(
        [[(?s)<div class="container manga-info">.*?<h5 class="widget-heading">([^<]+)</h5>]], body) or slug),
      cover = cover_url(cover),
      status = host.text.normalize_status(clean(dd_after(body, "Status"))),
      tags = tags,
      authors = names_of(dd_after(body, "Author")),
      artists = names_of(dd_after(body, "Artist")),
      description = host.text.strip_html(host.re2.capture(
        [[(?s)<div class="note note-default margin-top-15">\s*<p>(.*?)</p>]], body) or ""),
      release_at = 0,
      url = BASE .. "/" .. slug,
    },
  }
end

-- ── chapters ───────────────────────────────────────────────────────────────
-- One page holds the whole list; rows are "<slug>/<chapter>", newest first.
-- Dates are relative without the trailing "ago" ("1 Year"), so add it.
local function release_epoch(raw)
  local s = clean(raw)
  if s:match("^%d+%s+%a+$") then
    s = s .. " ago"
  end
  return tonumber(host.text.date_epoch(s)) or 0
end

local function chapters(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "manga-doom: missing id" }
  end
  local body, err = fetch_body(BASE .. "/" .. slug)
  if not body then
    return { ok = false, error = err }
  end
  local list = host.re2.capture([[(?s)<ul class="chapter-list">(.*?)</ul>]], body)
  if not list then
    return { ok = false, error = "manga-doom: no chapter list for " .. slug }
  end
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(
    [[<a href="https://manga-doom[.]com/[^"]+/([^"/]+)"[^>]*>\s*<span class="val">([^<]*)</span>\s*<span class="date">([^<]*)</span>]],
    list)) do
    local token, title, date = m[2], clean(m[3]), m[4]
    if token and not seen[token] then
      seen[token] = true
      out[#out + 1] = {
        id = slug .. "/" .. token,
        number = tonumber(token) or tonumber(host.text.chapter_num(title)) or 0,
        title = title,
        release_at = release_epoch(date),
      }
    end
  end
  if #out == 0 then
    return { ok = false, error = "manga-doom: empty chapter list for " .. slug }
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

-- ── pages ──────────────────────────────────────────────────────────────────
-- id is "<slug>/<chapter>"; the all-pages view lists every image at once.
local function pages(params)
  local id = trim(params.id or "")
  if id == "" or not id:find("/", 1, true) then
    return { ok = false, error = "manga-doom: bad chapter id " .. id }
  end
  local body, err = fetch_body(BASE .. "/" .. id .. "/all-pages")
  if not body then
    return { ok = false, error = err }
  end
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[<img src="([^"]+)"[^>]*class="img-responsive[^"]*"]], body)) do
    local url = m[2]
    if url and url:find("redirectto.cc", 1, true) and not seen[url] then
      seen[url] = true
      out[#out + 1] = url
    end
  end
  if #out == 0 then
    return { ok = false, error = "manga-doom: no pages for " .. id }
  end
  return { ok = true, data = out }
end

local methods = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = methods[req.method]
  if fn then
    return fn(req.params or {})
  end
  if req.method == "genres" then
    local _ = genre_table()
    if not GENRE_NAMES then
      return { ok = false, error = "manga-doom: genre vocabulary unavailable" }
    end
    return { ok = true, data = GENRE_NAMES }
  end
  if req.method == "slug_of" then
    local url = tostring((req.params or {}).url or "")
    local slug = url:match("manga%-doom%.com/([^/?#]+)") or url:match("^([%w%-_]+)$")
    return { ok = true, data = { slug = slug or "" } }
  end
  return { ok = false, error = "manga-doom: unknown method " .. tostring(req.method) }
end
