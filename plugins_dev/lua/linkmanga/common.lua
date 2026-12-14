-- Linkmanga (linkmanga.com): WordPress Madara theme. Its HTML paths
-- (/manga/*, /?s=..., /manga-genre/*) sit behind Cloudflare, but three doors
-- are open to plain curl and they carry most of the data:
--
--   POST /wp-admin/admin-ajax.php  action=wp-manga-search-manga&title=<q>
--        -> {success:true,data:[{title,url,type}]}   (the site's own SERP feed)
--   /wp-admin/admin-ajax.php?action=wp-manga-search-manga&title=<q> (GET, same)
--   images: plain WordPress uploads on linkmanga.com (200 image/jpeg, no
--        referer needed)
--
-- Everything else -- detail metadata, the chapter list, the reader images --
-- needs the real page, so fetch_html() tries curl first and falls back to the
-- app browser (the mangakakalot pattern), which clears the challenge in a
-- couple of seconds and hands back ready DOM.
local SITE = "https://linkmanga.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local OPTS = { timeout_ms = 30000, headers = { ["User-Agent"] = UA } }

local function curl(url)
  local ok, body = pcall(host.http.fetch_body, url, OPTS)
  if ok and type(body) == "string" and #body > 0 then
    return body
  end
  return nil
end

local function browser(url)
  host.browser.call("goto", { url = url, timeout_ms = 60000 })
  host.browser.call("wait", { expression = "!document.title.includes('Just a moment')", timeout_ms = 45000 })
  host.browser.call("wait", { expression = "document.readyState == 'complete'", timeout_ms = 20000 })
  local h = host.browser.call("evaluate", { script = "document.documentElement.outerHTML" })
  if type(h) == "string" and #h > 0 then
    return h
  end
  return nil
end

local function fetch_html(url)
  return curl(url) or browser(url)
end

-- admin-ajax.php answers JSON for POST; the GET variant takes the same params.
local function ajax_search(q)
  local body, err = host.http.fetch_body(
    SITE .. "/wp-admin/admin-ajax.php?action=wp-manga-search-manga&title=" .. host.url_encode(q), OPTS)
  if not body or #body == 0 then
    return nil, "linkmanga: ajax search failed " .. tostring(err)
  end
  local ok, doc = pcall(json.decode, body)
  if not ok or type(doc) ~= "table" or type(doc.data) ~= "table" then
    return nil, "linkmanga: bad ajax json"
  end
  return doc
end

local function clean(s)
  return host.text.clean(tostring(s or ""))
end

-- SERP feed rows: title + absolute manga url. The slug is the url's last
-- segment (the site's own title key).
local function feed_rows(doc)
  local out = {}
  for _, r in ipairs((doc and doc.data) or {}) do
    local slug = tostring(r.url or ""):match("/manga/([^/?#]+)")
    if slug then
      out[#out + 1] = { slug = slug, name = clean(r.title) }
    end
  end
  return out
end

-- SERP cards (the HTML page's own grid): one .row.c-tabs-item__content block
-- per hit, cover in the thumb anchor, title in the h3 anchor.
local function card_rows(html)
  local hrefs = host.html.attr(html or "", "div.row.c-tabs-item__content div.post-title a", "href") or {}
  local titles = host.html.select(html or "", "div.row.c-tabs-item__content div.post-title a") or {}
  local covers = host.html.attr(html or "", "div.row.c-tabs-item__content div.tab-thumb img", "src") or {}
  local out = {}
  for i, href in ipairs(hrefs) do
    local slug = href:match("/manga/([^/?#]+)")
    if slug then
      out[#out + 1] = { slug = slug, name = clean(titles[i]), cover = covers[i] or "" }
    end
  end
  return out
end

-- The SERP heading prints "10 RESULTS FOR \"ISEKAI\"" -- the page's own count.
local function total_of(html)
  local raw = host.re2.capture([[(?i)([0-9,]+)\s+results?\s+for]], html or "")
  if not raw then
    return nil
  end
  return tonumber((raw:gsub(",", "")))
end

-- Chapter rows: <li class="wp-manga-chapter"> with the reader anchor and a
-- <span class="chapter-release-date"><i>December 10, 2026</i></span>. The
-- printed label is the number source ("chapter 40.2", "chapter 1 - Lloyd
-- wants to become a Soldier"); the date layout is "%B %d, %Y".
local function chapter_rows(html)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li class="wp-manga-chapter[^"]*">(.*?)</li>]], html or "") or {}) do
    local block = m[1] or ""
    local href = host.re2.capture([[<a href="([^"]+)]], block)
    if href then
      local label = clean(host.re2.capture([[(?s)>\s*([^<]*[Cc]hapter[^<]*?)\s*</a>]], block))
      local iso = host.re2.capture([[<i>([^<]+)</i>]], block)
      local number = tonumber(host.text.chapter_num(label or ""))
        or tonumber(host.text.chapter_num((href:match("([^/]+)/*$")) or "")) or 0
      out[#out + 1] = {
        href = href,
        number = number,
        title = label ~= "" and label or ("Chapter " .. tostring(number)),
        release_at = iso and host.text.date_epoch(clean(iso)) or 0,
      }
    end
  end
  return out
end

-- Detail page fields: the profile header prints the h1, the summary_image
-- cover, author/genre/status rows in .post-content_item, and the synopsis in
-- .description-summary p.
local function detail_fields(html)
  local body = html or ""
  local tags = {}
  for _, m in ipairs(host.re2.find_all([[(?s)class="genres-content">(.*?)</div>]], body) or {}) do
    for _, a in ipairs(host.re2.find_all([[>([^<]+)</a>]], m[1] or "") or {}) do
      local t = clean(a[2])
      if t ~= "" then
        tags[#tags + 1] = t
      end
    end
  end
  local author = clean(host.re2.capture([[(?s)class="author-content">\s*<a[^>]*>\s*([^<]+?)\s*</a>]], body))
  return {
    name = clean(host.re2.capture([[(?s)<div class="post-title">\s*<h1>\s*([^<]+?)\s*</h1>]], body)),
    cover = host.re2.capture([[class="summary_image">\s*<a[^>]*>\s*<img[^>]*src="([^"]+)]], body) or "",
    status = host.text.normalize_status(
      host.re2.capture([[(?s)<div class="summary-heading">\s*<h5>\s*Status\s*</h5>\s*</div>\s*<div class="summary-content">\s*([^<]+?)\s*</div>]], body) or ""),
    author = author,
    tags = tags,
    description = clean(host.text.strip_html(host.re2.capture([[(?s)<div class="summary__content show-more">(.*?)</div>]], body))),
  }
end

-- Reader page images: img.wp-manga-chapter-img in document order. The src
-- attribute prints with surrounding tabs/newlines ("\n\t\t\t\n\t\t\thttps://"),
-- so it is trimmed; the site's own uploads host is the allowlist.
local function page_urls(html)
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[<img[^>]*wp-manga-chapter-img[^>]*>]], html or "") or {}) do
    local tag = m[1] or ""
    local u = tag:match('src="([^"]+)"') or tag:match('data%-src="([^"]+)"')
    if u then
      u = host.text.trim(u)
      if u ~= "" and not seen[u] then
        seen[u] = true
        out[#out + 1] = u
      end
    end
  end
  return out
end

-- Genre taxonomy: the advanced-search panel on the SERP carries every genre
-- as <input id="<slug>" value="<slug>" name="genre[]"> + <label for="<slug>">.
-- The browser serializes the DOM without the trailing " />" that the served
-- HTML prints, so that part is optional here.
local function genre_rows(html)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[<input id="[^"]*" value="([^"]*)" name="genre\[\]" type="checkbox"\s*/?>\s*<label for="[^"]*">\s*([^<]+?)\s*</label>]], html or "") or {}) do
    local name = clean(m[3])
    if name ~= "" then
      out[#out + 1] = name
    end
  end
  table.sort(out)
  return out
end

local function series_url(slug)
  return SITE .. "/manga/" .. tostring(slug) .. "/"
end

return {
  SITE = SITE,
  curl = curl,
  browser = browser,
  fetch_html = fetch_html,
  ajax_search = ajax_search,
  clean = clean,
  feed_rows = feed_rows,
  card_rows = card_rows,
  total_of = total_of,
  chapter_rows = chapter_rows,
  detail_fields = detail_fields,
  page_urls = page_urls,
  genre_rows = genre_rows,
  series_url = series_url,
}
