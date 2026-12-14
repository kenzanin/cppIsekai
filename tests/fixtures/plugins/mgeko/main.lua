-- Verbatim pure helpers from plugins_dev/lua/mgeko/common.lua, isolated from
-- the HTTP calls. The task: search cards, chapter rows (label + <time>),
-- detail fields, reader page images and the browse-page genre chips all parse
-- from captured markup with RE2 patterns (never Lua %- escapes).
local function clean(s)
  return host.text.clean(tostring(s or ""))
end

local function date_epoch(raw)
  local s = clean(raw)
  if s == "" then
    return 0
  end
  s = s:gsub("^(%a+)%.%s*", "%1 ")
  return host.text.date_epoch(s) or 0
end

local function chapter_number(label, href)
  local n = host.text.chapter_num(label or "")
  if n == nil then
    n = host.text.chapter_num((tostring(href or ""):match("([^/]+)/*$")) or "")
  end
  return tonumber(n) or 0
end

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

function handle(req)
  if req.method == "date_epoch" then
    return { ok = true, data = { epoch = date_epoch(req.params.raw) } }
  end
  if req.method == "chapter_number" then
    return { ok = true, data = { number = chapter_number(req.params.label, req.params.href) } }
  end
  if req.method == "card_rows" then
    return { ok = true, data = { rows = card_rows(req.params.html) } }
  end
  if req.method == "chapter_rows" then
    return { ok = true, data = { rows = chapter_rows(req.params.html) } }
  end
  if req.method == "detail_fields" then
    return { ok = true, data = detail_fields(req.params.html) }
  end
  if req.method == "page_urls" then
    return { ok = true, data = { pages = page_urls(req.params.html) } }
  end
  if req.method == "genre_names" then
    return { ok = true, data = { names = genre_names(req.params.html) } }
  end
  return { ok = false, error = "unknown method" }
end
