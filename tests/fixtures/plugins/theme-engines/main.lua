-- Fixture: verbatim copies of the extraction cores from the three shared theme
-- libs, minus HTTP. What must stay pinned is the coupling that breaks silently:
--   * lazy <img> url precedence (data-src beats the data: placeholder),
--   * the site-chrome denylist (header art is not page 1),
--   * generation auto-detection (grid/hash/table selectors are exclusive),
--   * Monochrome's chapter-id round trip (manga~chapter~version~length).
-- The table-row parser is required from the real lib (not copied) so a drift in
-- number/title/date extraction fails the suite. The lib installs a global
-- `handle`; this fixture defines its own below, so that one wins.
local catalog = require("mangacatalog")
local function img_url(tag)
  for _, pat in ipairs({ 'data%-src="([^"]+)"', 'data%-lazy%-src="([^"]+)"', 'srcset="([^",%s]+)', 'src="([^"]+)"' }) do
    local u = tag:match(pat)
    if u and (u:sub(1, 4) == "http" or u:sub(1, 2) == "//") then
      return u
    end
  end
  return nil
end

local DENY = { "header-background", "branding", "avatar", "logo", "cropped-" }

local function denied(tag)
  local low = tag:lower()
  for _, d in ipairs(DENY) do
    if low:find(d, 1, true) then
      return true
    end
  end
  return false
end

local function solo_pages(html)
  local out, seen = {}, {}
  for _, tag in ipairs(host.re2.find_all([[<img[^>]*>]], html) or {}) do
    local whole = tag[1] or ""
    if not denied(whole) then
      local u = img_url(whole)
      if u and u:find("blogger.googleusercontent.com", 1, true) and not seen[u] then
        seen[u] = true
        out[#out + 1] = u
      end
    end
  end
  return out
end

-- MangaCatalog generation detection: first selector that yields rows wins.
local CHAP_SELS = {
  { sel = "div.w-full > div.bg-bg-secondary > div.grid div.col-span-4 > a", marker = "grid" },
  { sel = "section#chapter-list li[data-chapter-entry] a",                  marker = "hash" },
  { sel = "tbody > tr a.btn-primary",                                       marker = "table" },
}

local function catalog_gen(html)
  for _, cand in ipairs(CHAP_SELS) do
    local hrefs = host.html.attr(html, cand.sel, "href") or {}
    if #hrefs > 0 then
      return cand.marker, hrefs
    end
  end
  return nil, {}
end

local PAGE_MARKERS = { "js-page", "pages__img" }

local function catalog_pages(html)
  local sel = nil
  for _, marker in ipairs(PAGE_MARKERS) do
    if html:find(marker, 1, true) then
      sel = marker
      break
    end
  end
  if sel == nil and html:match('alt="[^"]*Page %d') then
    sel = "alt"
  end
  if sel == nil then
    return nil, {}
  end
  local out, seen = {}, {}
  for _, tag in ipairs(host.re2.find_all([[<img[^>]*>]], html) or {}) do
    local whole = tag[1] or ""
    local hit = (sel == "js-page" and whole:find("js-page", 1, true))
      or (sel == "pages__img" and whole:find("pages__img", 1, true))
      or (sel == "alt" and whole:match('alt="[^"]*Page %d'))
    if hit then
      local u = img_url(whole)
      if u and not seen[u] then
        seen[u] = true
        out[#out + 1] = u
      end
    end
  end
  return sel, out
end

-- Monochrome: chapter id round trip.
local function mono_id(manga, chapter, version, length)
  return table.concat({ manga, chapter, version, length }, "~")
end

local function mono_split(id)
  local manga, chapter, version, length = id:match("^([^~]+)~([^~]+)~([^~]+)~([^~]+)$")
  if not manga then
    return nil
  end
  return { manga = manga, chapter = chapter, version = version, length = tonumber(length) or 0 }
end

local function mono_pages(id, api)
  local s = mono_split(id)
  if not s then
    return {}
  end
  local out = {}
  for n = 1, s.length do
    out[#out + 1] = api .. "/media/" .. s.manga .. "/" .. s.chapter .. "/" .. n .. ".jpg?version=" .. s.version
  end
  return out
end

function handle(req)
  local p = req.params or {}
  if req.method == "solo_pages" then
    return { ok = true, data = solo_pages(p.html or "") }
  end
  if req.method == "catalog_table_row" then
    return { ok = true, data = catalog.table_row_meta(tostring(p.row or "")) }
  end
  if req.method == "catalog_href_num" then
    -- same fallback rule as plugins_dev/lib/mangacatalog.lua chapters()
    local href = tostring(p.href or "")
    local slug = href:match("([^/]+)/*$") or href
    return { ok = true, data = host.text.chapter_num(slug) }
  end
  if req.method == "catalog_gen" then
    local gen, hrefs = catalog_gen(p.html or "")
    return { ok = true, data = { gen = gen, hrefs = hrefs } }
  end
  if req.method == "catalog_pages" then
    local gen, urls = catalog_pages(p.html or "")
    return { ok = true, data = { gen = gen, urls = urls } }
  end
  if req.method == "mono_id" then
    return { ok = true, data = mono_id(tostring(p.manga), tostring(p.chapter), tostring(p.version), tostring(p.length)) }
  end
  if req.method == "mono_split" then
    return { ok = true, data = mono_split(tostring(p.id or "")) }
  end
  if req.method == "mono_pages" then
    return { ok = true, data = mono_pages(tostring(p.id or ""), tostring(p.api or "https://api.manga.d34d.one")) }
  end
  if req.method == "solo_slug" then
    -- same slug rule as plugins_dev/lib/solomanga.lua
    local s = tostring(p.title or ""):lower():gsub("[^%w]+", "-"):gsub("^%-+", ""):gsub("%-+$", "")
    return { ok = true, data = s }
  end
  if req.method == "solo_arc_num" then
    -- arc offset rule from solomanga.lua chapters(): the capture keeps the dash
    -- before "chapter" and must be trimmed or no offset ever matches.
    local offsets = { ["tobaku-mokushiroku-kaiji"] = 0, ["tobaku-hakairoku-kaiji"] = 38 }
    local num = tonumber(p.num) or 0
    local arc = tostring(p.href or ""):match("/manga/(.+%-)chapter%-")
    arc = arc and (arc:gsub("%-$", "")) or nil
    local off = arc and offsets[arc]
    if off then
      num = num == 0 and 0 or off + num
    end
    return { ok = true, data = num }
  end
  if req.method == "solo_genres" or req.method == "catalog_genres" or req.method == "mono_genres" then
    return { ok = true, data = {} }
  end
  return { ok = false, error = "unknown method " .. tostring(req.method) }
end
