-- Verbatim pure helpers from plugins_dev/lua/godacomic/common.lua, isolated
-- from HTTP. The task: search cards, chapter rows (data-cs + printed label),
-- detail fields (h1 with a nested status chip), reader data-srcs minus the
-- promo banner, and tag chips with their href slugs.
local function clean(s)
  return host.text.clean(tostring(s or ""))
end

local tag_slugs = {}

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

-- Mirror-fallback seam, pure: the chapter store key chapters() writes and the
-- slug|number it splits back for comick_pages().
local function ch_key(id, slug, number)
  return "ch:" .. tostring(id), tostring(slug) .. "|" .. string.format("%g", number)
end

local function ch_key_parse(v)
  return tostring(v or ""):match("^(.-)|([%d.]+)$")
end

-- The comick fallback resolves a differently-prefixed slug through search;
-- these two pure steps are the whole local decision (the rest is JSON HTTP).
local function comick_query(slug)
  return (tostring(slug):gsub("^%d+%-", ""):gsub("%-", " "))
end

local function comick_hid(list, number)
  for _, c in ipairs((list and list.data) or {}) do
    if type(c) == "table" and tonumber(c.chap) == number then
      return c.hid
    end
  end
  return nil
end

-- Source choice: live mirror stands, dead mirror swaps in the fallback, and
-- with neither NO urls are returned (dead urls would tarpit /cache/img).
local function fallback_pages(pages, alive, alt)
  if alive then
    return pages
  end
  if alt then
    return alt
  end
  return {}
end

function handle(req)
  local p = req.params or {}
  if req.method == "card_rows" then
    return { ok = true, data = { rows = card_rows(p.html) } }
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
    local names = genre_rows(p.html)
    local slugs = {}
    for _, n in ipairs(names) do
      slugs[n] = tag_slugs[n]
    end
    return { ok = true, data = { names = names, slugs = slugs } }
  end
  if req.method == "ch_key" then
    local key, val = ch_key(p.id, p.slug, p.number)
    return { ok = true, data = { key = key, value = val } }
  end
  if req.method == "ch_key_parse" then
    local slug, number = ch_key_parse(p.value)
    return { ok = true, data = { slug = slug, number = number } }
  end
  if req.method == "fallback_pages" then
    return { ok = true, data = { pages = fallback_pages(p.pages, p.alive, p.alt) } }
  end
  if req.method == "comick_query" then
    return { ok = true, data = { query = comick_query(p.slug) } }
  end
  if req.method == "comick_hid" then
    return { ok = true, data = { hid = comick_hid(p.list, p.number) } }
  end
  return { ok = false, error = "unknown method" }
end
