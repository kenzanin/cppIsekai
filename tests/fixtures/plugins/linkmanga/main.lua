-- Verbatim pure helpers from plugins_dev/lua/linkmanga/common.lua, isolated
-- from HTTP and the browser. The task: SERP feed rows, SERP cards + heading
-- count + pager, chapter rows (printed label + "%B %d, %Y" date), detail
-- fields, reader img.wp-manga-chapter-img srcs (tabs/newlines trimmed), and
-- the advanced-search genre checkboxes.
local function clean(s)
  return host.text.clean(tostring(s or ""))
end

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

local function total_of(html)
  local raw = host.re2.capture([[(?i)([0-9,]+)\s+results?\s+for]], html or "")
  if not raw then
    return nil
  end
  return tonumber((raw:gsub(",", "")))
end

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

function handle(req)
  local p = req.params or {}
  if req.method == "feed_rows" then
    return { ok = true, data = { rows = feed_rows(p.doc) } }
  end
  if req.method == "card_rows" then
    return { ok = true, data = { rows = card_rows(p.html) } }
  end
  if req.method == "total_of" then
    return { ok = true, data = { total = total_of(p.html) } }
  end
  if req.method == "chapter_rows" then
    return { ok = true, data = { rows = chapter_rows(p.html) } }
  end
  if req.method == "detail_fields" then
    return { ok = true, data = detail_fields(p.html) }
  end
  if req.method == "page_urls" then
    return { ok = true, data = { pages = page_urls(p.html) } }
  end
  if req.method == "genre_rows" then
    return { ok = true, data = { names = genre_rows(p.html) } }
  end
  return { ok = false, error = "unknown method" }
end
