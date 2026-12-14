-- GodaComic (manhuascans.org): Astro-rendered HTML site backed by two JSON-ish
-- fragments. Search is /s/<q>?page=N (30 cards/page, total in the heading);
-- tag browse is /manga-tag/<slug>/page/N (18/page). Detail is /manga/<slug>;
-- the chapter list is NOT on it -- /chapterlist/<slug> carries data-mid and
-- /manga/get?mid=<mid>&mode=all answers the full list as an HTML fragment
-- (117 rows for a 100-chapter series). Reader pages come from
-- /chapter/getcontent?m=<mid>&c=<cs>, which needs both ids, so a chapter id is
-- "<mid>:<cs>". All three fragment endpoints answer 403 without a Referer.
--
-- Page images live on chapt.top (Cloudflare): a request with the site's
-- referer passes (s3-nl-01 mirrors answer 200 image/webp), a bare one gets a
-- 403 -- hence image_referer in the manifest.
local SITE = "https://manhuascans.org"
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

return {
  SITE = SITE,
  get = get,
  clean = clean,
  tag_slugs = tag_slugs,
  card_rows = card_rows,
  chapter_rows = chapter_rows,
  detail_fields = detail_fields,
  page_urls = page_urls,
  genre_rows = genre_rows,
  series_url = series_url,
}
