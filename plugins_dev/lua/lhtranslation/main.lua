-- lhtranslation.net: WordPress Madara, HTML scraping. Port of goIsekai
-- examples/plugins/lua/lhtranslation to the cppIsekai host ABI.
-- Search/genre archives are SSR cards (`<a href=.../manga/slug/ title>` + lazy
-- `data-src` cover); chapters come from the Madara ajax endpoint (POST, the
-- X-Requested-With header is the gate, newest-first as returned); reader
-- images are img.wp-manga-chapter-img data-src (whitespace-padded -> trim).
local BASE = "https://lhtranslation.net"

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function clean(s)
  return host.text.unescape(trim(s))
end

-- ── search ─────────────────────────────────────────────────────────────────
-- Card anchor carries the slug + title; the cover sits in the lazy img right
-- after (data-src real URL, src is the dflazy placeholder). Same shape on
-- search results and /manga-genre/ archives (verified 2026-11-28).
local CARD = [[<a href="[^"]*/manga/([a-z0-9%-]+)/"[^>]*?title="([^"]*)">\s*<img[^>]*?data-src="([^"]+)"]]

local function search(params)
  local q = trim(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  local genres = params.genres
  local url
  if type(genres) == "table" and #genres > 0 then
    -- Madara genre archive; the filter is the slug segment (accept name or slug).
    local slug = (tostring(type(genres[1]) == "string" and genres[1] or "")):lower():gsub("%W", "-")
    url = BASE .. "/manga-genre/" .. host.url_encode(slug) .. "/"
    if page > 1 then
      url = url .. "page/" .. page .. "/"
    end
  else
    url = BASE .. "/?s=" .. host.url_encode(q) .. "&post_type=wp-manga"
    if page > 1 then
      url = url .. "&paged=" .. page
    end
  end
  local body, err = host.http.fetch_body(url)
  if not body then
    return { ok = false, error = err or "lhtranslation: search failed" }
  end
  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all(CARD, body)) do
    local slug, title, cover = m[2], m[3], m[4]
    if slug and slug ~= "" and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = {
        id = slug,
        name = clean(title),
        cover = trim(cover),
        url = BASE .. "/manga/" .. slug .. "/",
      }
    end
  end
  -- The whole catalogue fits one page (12 titles; no deeper archive rendered).
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end

-- ── detail ─────────────────────────────────────────────────────────────────
local function detail(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "lhtranslation: missing id" }
  end
  local body, err = host.http.fetch_body(BASE .. "/manga/" .. host.url_encode(slug) .. "/")
  if not body then
    return { ok = false, error = err or "lhtranslation: detail failed" }
  end

  -- Madara summary panel: block 1 is Release, block 2 is Status.
  local status_blocks = host.html.select(body, ".post-status .summary-content")
  local authors = {}
  for _, a in ipairs(host.html.select(body, ".author-content a")) do
    a = clean(a)
    if a ~= "" then
      authors[#authors + 1] = a
    end
  end
  local artists = {}
  for _, a in ipairs(host.html.select(body, ".artist-content a")) do
    a = clean(a)
    if a ~= "" then
      artists[#artists + 1] = a
    end
  end
  local tags = {}
  for _, t in ipairs(host.html.select(body, ".genres-content a")) do
    t = clean(t)
    if t ~= "" then
      tags[#tags + 1] = t
    end
  end

  return {
    ok = true,
    data = {
      id = slug,
      name = clean(host.re2.capture([[<h1[^>]*>\s*(.-)</h1>]], body) or slug),
      cover = trim(host.re2.capture([[(?s)class="summary_image".*?data%-src="([^"]+)"]], body) or ""),
      status = host.text.normalize_status(trim(status_blocks[2] or "")),
      tags = tags,
      release_at = 0, -- no machine date on the title page
      description = host.text.clean(host.html.select(body, ".summary__content")[1] or ""),
      authors = authors,
      artists = artists,
      url = BASE .. "/manga/" .. slug .. "/",
    },
  }
end

-- ── chapters ───────────────────────────────────────────────────────────────
-- POST /m/<slug>/ajax/chapters/ (GET returns the page, not the fragment).
local function chapters(params)
  local slug = trim(params.id or "")
  if slug == "" then
    return { ok = false, error = "lhtranslation: missing id" }
  end
  local body, err = host.http.fetch_body(BASE .. "/manga/" .. host.url_encode(slug) .. "/ajax/chapters/", {
    method = "POST",
    body = "",
    headers = { ["X-Requested-With"] = "XMLHttpRequest" },
  })
  if not body then
    return { ok = false, error = err or "lhtranslation: chapters failed" }
  end

  local out = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li class="wp-manga-chapter[^>]*>(.*?)</li>]], body)) do
    local li = m[2] or "" -- find_all rows are 1-based group arrays, not strings
    local href = li:match('href="([^"]+/manga/[^"]+/chapter%-[^"]+)"')
    local label = li:match("<a[^>]*>%s*([^<]-)%s*</a>")
    if href and label and label ~= "" then
      local cid = href:match("/manga/[^/]+/([^/]+)/$")
      out[#out + 1] = {
        id = slug .. ":" .. (cid or label),
        number = host.text.chapter_num(label) or 0,
        title = clean(label),
        -- "November 15, 2026" -- host date layouts cover Madara's.
        release_at = host.text.date_epoch(trim(li:match("<i>([^<]+)</i>"))) or 0,
      }
    end
  end
  if #out == 0 then
    return { ok = false, error = "lhtranslation: no chapters for " .. slug }
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

-- ── pages ──────────────────────────────────────────────────────────────────
local function pages(params)
  local slug, cid = trim(params.id or ""):match("^([%w%-]+):([%w%-]+)$")
  if not slug then
    return { ok = false, error = "lhtranslation: chapter id must be slug:chapter, got " .. tostring(params.id) }
  end
  local body, err = host.http.fetch_body(BASE .. "/manga/" .. slug .. "/" .. cid .. "/")
  if not body then
    return { ok = false, error = err or "lhtranslation: pages failed" }
  end
  -- Madara lazy themes park the real URL in data-src (whitespace-padded).
  local srcs = host.html.attr(body, "img.wp-manga-chapter-img", "data-src")
  if #srcs == 0 then
    srcs = host.html.attr(body, "img.wp-manga-chapter-img", "src")
  end
  local out = {}
  for _, s in ipairs(srcs) do
    s = trim(s)
    if s ~= "" then
      out[#out + 1 ] = s
    end
  end
  if #out == 0 then
    return { ok = false, error = "lhtranslation: no pages for " .. tostring(params.id) }
  end
  return { ok = true, data = out }
end

-- Genre vocabulary from the search form's genre[] checkboxes (live 2026-11-28);
-- slug is the /manga-genre/ segment, name the label.
local GENRES = {
  { "action", "Action" },
  { "adult", "Adult" },
  { "adventure", "Adventure" },
  { "anime", "Anime" },
  { "cartoon", "Cartoon" },
  { "comedy", "Comedy" },
  { "comic", "Comic" },
  { "cooking", "Cooking" },
  { "detective", "Detective" },
  { "doujinshi", "Doujinshi" },
  { "drama", "Drama" },
  { "ecchi", "Ecchi" },
  { "fantasy", "Fantasy" },
  { "gender-bender", "Gender Bender" },
  { "harem", "Harem" },
  { "historical", "Historical" },
  { "horror", "Horror" },
  { "josei", "Josei" },
  { "live-action", "Live action" },
  { "manga", "Manga" },
  { "manhua", "Manhua" },
  { "manhwa", "Manhwa" },
  { "martial-arts", "Martial Arts" },
  { "mature", "Mature" },
  { "mecha", "Mecha" },
  { "mystery", "Mystery" },
  { "one-shot", "One shot" },
  { "psychological", "Psychological" },
  { "romance", "Romance" },
  { "school-life", "School Life" },
  { "sci-fi", "Sci-fi" },
  { "seinen", "Seinen" },
  { "shoujo", "Shoujo" },
  { "shoujo-ai", "Shoujo Ai" },
  { "shounen", "Shounen" },
  { "shounen-ai", "Shounen Ai" },
  { "slice-of-life", "Slice of Life" },
  { "smut", "Smut" },
  { "soft-yaoi", "Soft Yaoi" },
  { "soft-yuri", "Soft Yuri" },
  { "sports", "Sports" },
  { "supernatural", "Supernatural" },
  { "tragedy", "Tragedy" },
  { "webtoon", "Webtoon" },
  { "yaoi", "Yaoi" },
  { "yuri", "Yuri" },
}

local methods = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = methods[req.method]
  if fn == nil then
    if req.method == "genres" then
      local names = {}
      for _, g in ipairs(GENRES) do
        names[#names + 1] = g[2]
      end
      return { ok = true, data = names }
    end
    return { ok = false, error = "unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
