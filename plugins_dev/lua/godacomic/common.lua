-- GodaComic (manhuascans.org): Astro-rendered HTML site backed by two JSON-ish
-- fragments. Search is /s/<q>?page=N (30 cards/page, total in the heading);
-- tag browse is /manga-tag/<slug>/page/N (18/page). Detail is /manga/<slug>;
-- the chapter list is NOT on it -- /chapterlist/<slug> carries data-mid and
-- /manga/get?mid=<mid>&mode=all answers the full list as an HTML fragment
-- (117 rows for a 100-chapter series). Reader pages come from
-- /chapter/getcontent?m=<mid>&c=<cs>, which needs both ids, so a chapter id is
-- "<mid>:<cs>". All three fragment endpoints answer 403 without a Referer.
--
-- Page images live on chapt.top (Cloudflare), one mirror host per release.
-- The site rotates them and a dead mirror answers a CF 504 to everything --
-- curl, the engine and a real browser alike -- so pages() swaps each dead
-- page for the same page on comick.art, the upstream these releases come from
-- (comk-w/comick/<slug>/<ch>/<name> == cdnN.comicknew.pictures/<slug>/.../
-- <n>.<ext>). The comick CDN wants the comick comic page as referer, so every
-- fallback url carries `#ref=<comick page>` (host image-fetch fragment).
local SITE = "https://manhuascans.org"
local COMICK = "https://comick.art"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local OPTS = { timeout_ms = 30000, headers = { ["User-Agent"] = UA } }

local function get(u, referer)
  local opts = OPTS
  if referer then
    opts = { timeout_ms = 30000, headers = { ["User-Agent"] = UA, ["Referer"] = referer } }
  end
  local body, err = host.http.fetch_body(u, opts)
  if not body or #body == 0 then
    return nil, "godacomic: fetch failed " .. tostring(err)
  end
  return body
end

local function clean(s)
  return host.text.clean(tostring(s or ""))
end

-- label -> tag slug, filled by genres(); the site's chips are the only place
-- that knows "Martial Arts" is /manga-tag/martial-arts while a near-duplicate
-- /manga-tag/martialarts also exists.
local tag_slugs = {}

-- Cards are <div class="pb-2"> blocks holding one anchor, one img.card and one
-- h3.cardtitle; the three lists stay aligned per card, so they are read as
-- parallel attribute/text vectors.
local function card_rows(html)
  local hrefs = host.html.attr(html or "", "div.cardlist a", "href") or {}
  local covers = host.html.attr(html or "", "div.cardlist img.card", "src") or {}
  local titles = host.html.select(html or "", "h3.cardtitle") or {}
  local out = {}
  for i, href in ipairs(hrefs) do
    local slug = href:match("/manga/([^/?#]+)")
    if slug then
      out[#out + 1] = { slug = slug, name = clean(titles[i]), cover = covers[i] or "" }
    end
  end
  return out
end

-- Chapter rows: <div class="chapteritem"> per row, one anchor carrying
-- data-ms/data-cs and one span.chaptertitle. The date span prints "May 17"
-- with no year, which the host's strptime layouts cannot place, so release_at
-- stays 0 rather than guessing the year.
local function chapter_rows(html)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<div class="chapteritem[^"]*"[^>]*>(.*?)</a>]], html or "") or {}) do
    local block = m[1] or ""
    local href = host.re2.capture([[href="([^"]+)]], block)
    local cs = host.re2.capture([[data-cs="([^"]+)]], block)
    local label = host.re2.capture([[(?s)class="chaptertitle[^"]*">\s*([^<]+?)\s*</span>]], block)
    if href and cs then
      local number = tonumber(host.text.chapter_num(label or "")) or 0
      out[#out + 1] = {
        href = href,
        cs = cs,
        number = number,
        title = clean(label) ~= "" and clean(label) or ("Chapter " .. tostring(number)),
      }
    end
  end
  return out
end

-- Detail page fields. The <h1> wraps the status chip in a nested span, so the
-- name capture stops at the first child tag instead of taking the h1 text.
local function detail_fields(html)
  local body = html or ""
  local tags = {}
  for _, m in ipairs(host.re2.find_all([[href="/manga-tag/[^"]+"[^>]*>\s*<span[^>]*>\s*#([^<]+?)\s*</span>]], body) or {}) do
    local t = clean(m[2])
    if t ~= "" then
      tags[#tags + 1] = t
    end
  end
  return {
    mid = host.re2.capture([[data-mid="([^"]+)]], body) or "",
    name = clean(host.re2.capture([[(?s)<h1 class="mb-2 text-xl font-medium">\s*([^<]+?)\s*<span]], body)),
    cover = host.re2.capture([[class="aspect-3-4"[^>]*>\s*<img[^>]*src="([^"]+)]], body) or "",
    status = host.text.normalize_status(host.re2.capture([[<span class="text-xs font-medium[^"]*">\s*([^<]+?)\s*</span>]], body) or ""),
    author = clean(host.re2.capture([[Author:</span>\s*<a[^>]*>\s*<span>\s*([^<]+?)\s*</span>]], body)),
    tags = tags,
    description = clean(host.text.strip_html(host.re2.capture([[(?s)<p class="text-medium line-clamp-4[^"]*">(.*?)</p>]], body))),
  }
end

-- Reader fragment images: the lazy data-src of every page, minus the site's
-- own promo banner (/comk/offer/), deduplicated (each img repeats itself in a
-- <noscript> twin).
local function page_urls(html)
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[data-src="([^"]+)]], html or "") or {}) do
    local u = m[2]
    if u and not u:find("/comk/offer/", 1, true) and not seen[u] then
      seen[u] = true
      out[#out + 1] = u
    end
  end
  return out
end

-- Tag chips on /allmanga/: href slug plus the printed "#Label".
local function genre_rows(html)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[href="/manga-tag/([^"/]+)"[^>]*>\s*<button[^>]*>\s*#([^<]+?)\s*</button>]], html or "") or {}) do
    local slug, name = m[2], clean(m[3])
    if slug and name ~= "" then
      tag_slugs[name] = slug
      out[#out + 1] = name
    end
  end
  table.sort(out)
  return out
end

local function series_url(slug)
  return SITE .. "/manga/" .. tostring(slug)
end

-- Source choice for a parsed page list: a live mirror stands; a dead one swaps
-- in the fallback; with neither, return NO urls -- persisting dead ones would
-- serve them verbatim from chapter_pages and tarpit every /cache/img.
local function fallback_pages(pages, alive, alt)
  if alive then
    return pages
  end
  if alt then
    return alt
  end
  return {}
end

-- True when \p u answers image bytes to a one-byte Range GET: cheap probe
-- (CF tarpits a dead mirror until its own 60s 504, so the probe gives up
-- early and calls that dead too).
local function alive(u)
  local res = host.http.fetch(u, {
    timeout_ms = 6000,
    headers = { ["User-Agent"] = UA, ["Referer"] = SITE .. "/", ["Range"] = "bytes=0-0" },
  })
  return res ~= nil and (res.status == 200 or res.status == 206)
end

-- Search words for the comick fallback. The disambiguation prefix differs
-- per site (godacomic "00-01-", comick "03-"), so stripping it and turning
-- dashes into spaces finds the same release in /api/search.
local function comick_query(slug)
  return (tostring(slug):gsub("^%d+%-", ""):gsub("%-", " "))
end

-- Chapter number -> hid from a comick chapter-list payload.
local function comick_hid(list, number)
  for _, c in ipairs((list and list.data) or {}) do
    if type(c) == "table" and tonumber(c.chap) == number then
      return c.hid
    end
  end
  return nil
end

-- Fallback pages: the same release on comick.art, the upstream these chapters
-- come from. Try the godacomic spelling and its prefix-stripped form first;
-- if neither has the chapter, search comick by words and walk its hits until
-- one has it (godacomic "00-01-" vs comick "03-" cannot be guessed locally).
-- Each url pins the comic page as referer: the comick CDN 403s without it.
local function comick_pages(slug, number)
  if slug == "" or number == nil then
    return nil
  end
  local num = string.format("%g", number)
  local tried = {}
  local function try(s)
    if s == "" or tried[s] then
      return nil
    end
    tried[s] = true
    local base = COMICK .. "/api/comics/" .. host.url_encode(s)
    local hid = comick_hid(host.http.get_json(base ..
      "/chapter-list?lang=en&chapOrder=asc&page=1", { timeout_ms = 20000 }), number)
    if not hid then
      return nil
    end
    local rel = host.http.get_json(base .. "/" .. hid .. "-chapter-" .. num .. "-en",
      { timeout_ms = 20000 })
    local ref = COMICK .. "/comic/" .. s
    local out = {}
    for _, img in ipairs(((rel or {}).chapter or {}).images or {}) do
      if type(img) == "table" and img.url then
        out[#out + 1] = tostring(img.url) .. "#ref=" .. ref
      end
    end
    return #out > 0 and out or nil
  end
  local stripped = slug:gsub("^%d+%-", "")
  local out = try(slug) or try(stripped)
  if out then
    return out
  end
  local found = host.http.get_json(COMICK .. "/api/search?q=" ..
    host.url_encode(comick_query(slug)), { timeout_ms = 15000 })
  local n = 0
  for _, c in ipairs((found and found.data) or {}) do
    if type(c) == "table" and type(c.slug) == "string" then
      out = try(c.slug)
      if out then
        return out
      end
      n = n + 1
      if n >= 6 then
        break
      end
    end
  end
  return nil
end

return {
  SITE = SITE,
  COMICK = COMICK,
  get = get,
  clean = clean,
  tag_slugs = tag_slugs,
  card_rows = card_rows,
  chapter_rows = chapter_rows,
  detail_fields = detail_fields,
  page_urls = page_urls,
  genre_rows = genre_rows,
  series_url = series_url,
  fallback_pages = fallback_pages,
  alive = alive,
  comick_query = comick_query,
  comick_hid = comick_hid,
  comick_pages = comick_pages,
}
