-- Mgeko (www.mgeko.cc): HTML site with one JSON endpoint for its own browse
-- grid. Search is /browse-comics/data/?q=...&page=N, which answers
-- {results_html, pagination_html, total_results, page, num_pages}; the cards
-- inside results_html carry slug, cover and title, so one fetch serves a page.
-- Detail and chapters are plain HTML: /manga/<slug>/ has the metadata and only
-- the newest ~50 chapters, /manga/<slug>/all-chapters/ has the whole list plus
-- a <time datetime> per row. The reader page holds every page image inline as
-- img.mgr-page (no browser needed) and ends with a credits strip that is not a
-- page.
--
-- host.re2 is RE2, not Lua patterns: '-' and '?' are literals there, so the
-- patterns below never use Lua's %- escapes.
local SITE = "https://www.mgeko.cc"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local OPTS = { timeout_ms = 30000, headers = { ["User-Agent"] = UA } }

local function get(u)
  local body, err = host.http.fetch_body(u, OPTS)
  if not body or #body == 0 then
    return nil, "mgeko: fetch failed " .. tostring(err)
  end
  return body
end

local function get_json(u)
  local body, err = get(u)
  if not body then
    return nil, err
  end
  local ok, doc = pcall(json.decode, body)
  if not ok or type(doc) ~= "table" then
    return nil, "mgeko: bad json"
  end
  return doc
end

local function clean(s)
  return host.text.clean(tostring(s or ""))
end

-- "Dec. 7, 2026, 9:23 a.m." -> epoch. The host's strptime layouts want "Dec 7,
-- 2026"; the site prints a period after short month names, so drop it.
local function date_epoch(raw)
  local s = clean(raw)
  if s == "" then
    return 0
  end
  s = s:gsub("^(%a+)%.%s*", "%1 ")
  return host.text.date_epoch(s) or 0
end

-- Chapter number from the printed label ("73-eng-li", "10.1-eng-li") and, when
-- the label carries no digit, from the href's last segment.
local function chapter_number(label, href)
  local n = host.text.chapter_num(label or "")
  if n == nil then
    n = host.text.chapter_num((tostring(href or ""):match("([^/]+)/*$")) or "")
  end
  return tonumber(n) or 0
end

-- Search cards: <article class="comic-card"> with the slug on every anchor and
-- an absolute imgsrv5 cover. results_html is a fragment, not a page.
local function card_rows(html)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<article class="comic-card">(.*?)</article>]], html or "") or {}) do
    local block = m[2] or m[1] or ""
    local slug = host.re2.capture([[/manga/([^/"]+)/]], block)
    local name = host.re2.capture([[(?s)class="comic-card__title">\s*<a[^>]*>\s*([^<]+)\s*</a>]], block)
    local cover = host.re2.capture([[<img src="([^"]+)]], block)
    if slug then
      out[#out + 1] = { slug = slug, name = clean(name), cover = cover or "" }
    end
  end
  return out
end

-- Chapter rows: every row is <li data-chapterno ...> holding one reader anchor
-- and, on the all-chapters page, one <time datetime>. The detail page's rows
-- carry a relative age inside chapter-number instead of a <time>, so the label
-- pattern stops at the first child tag.
local function chapter_rows(html)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li data-chapterno.*?</li>]], html or "") or {}) do
    local block = m[1] or ""
    local href = host.re2.capture([[<a href="([^"]+)]], block)
    if href then
      local label = host.re2.capture([[(?s)class="chapter-title">\s*([^<]+)\s*</strong>]], block)
        or host.re2.capture([[(?s)class="chapter-number"[^>]*>\s*([^<]+)\s*<]], block)
      local iso = host.re2.capture([[datetime="([^"]+)]], block)
      local number = chapter_number(label, href)
      out[#out + 1] = {
        href = href,
        number = number,
        title = clean(label) ~= "" and clean(label) or ("Chapter " .. tostring(number)),
        release_at = date_epoch(iso or ""),
      }
    end
  end
  return out
end

local function detail_fields(html)
  local body = html or ""
  local tags = {}
  for _, m in ipairs(host.re2.find_all([[(?s)href="/browse-comics/\?genre_included=[^"]*"[^>]*class="property-item">\s*([^<]+)\s*</a>]], body) or {}) do
    local t = clean(m[2])
    if t ~= "" then
      tags[#tags + 1] = t
    end
  end
  local author = clean(host.re2.capture([[itemprop="author">([^<]+)]], body))
  return {
    name = clean(host.re2.capture([[(?s)<h1[^>]*class="novel-title[^"]*"[^>]*>\s*([^<]+)\s*</h1>]], body)),
    cover = host.re2.capture([[og:image" content="([^"]+)]], body) or "",
    status = host.text.normalize_status(host.re2.capture([[(?s)<strong class="[^"]*">\s*([^<]+)\s*</strong>\s*<small>Status]], body) or ""),
    authors = author ~= "" and { author } or {},
    tags = tags,
    description = clean(host.text.strip_html(host.re2.capture([[(?s)<p class="description">(.*?)</p>]], body))),
  }
end

-- Reader page images: img.mgr-page in document order. The trailing credits
-- strip shares the class but is not a page.
local function page_urls(html)
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[<img[^>]*>]], html or "") or {}) do
    local tag = m[1] or ""
    if tag:find("mgr%-page") and not tag:find("credits%-mgeko") then
      local u = tag:match('src="([^"]+)"')
      if u and not seen[u] then
        seen[u] = true
        out[#out + 1] = u
      end
    end
  end
  return out
end

-- Genre chips live on the browse page's filter panel as data-value attributes.
local function genre_names(html)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[data-group="include_genres" data-value="([^"]+)]], html or "") or {}) do
    local g = clean(m[2])
    if g ~= "" then
      out[#out + 1] = g
    end
  end
  table.sort(out)
  return out
end

local function series_url(slug)
  return SITE .. "/manga/" .. tostring(slug) .. "/"
end

-- Chapters come from all-chapters when the detail page offers it (the detail
-- page truncates to the newest ~50); the same row shape is parsed either way.
local function chapter_source(detail_html, slug)
  if (detail_html or ""):find("/all%-chapters/") then
    local body = get(SITE .. "/manga/" .. tostring(slug) .. "/all-chapters/")
    if body then
      return body
    end
  end
  return detail_html
end

return {
  SITE = SITE,
  get = get,
  get_json = get_json,
  clean = clean,
  date_epoch = date_epoch,
  chapter_number = chapter_number,
  card_rows = card_rows,
  chapter_rows = chapter_rows,
  detail_fields = detail_fields,
  page_urls = page_urls,
  genre_names = genre_names,
  series_url = series_url,
  chapter_source = chapter_source,
}
