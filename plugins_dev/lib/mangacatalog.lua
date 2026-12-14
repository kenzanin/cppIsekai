-- MangaCatalog theme engine: one shared lib, one manifest per site.
--
-- Site shape (verified live 2026-12-11): one franchise per site, but each site
-- carries several titles (main run, colored, spin-offs). The title page holds
-- details AND the chapter list; the chapter page holds the images.
--
-- Per-site manifest params:
--   site_url, titles = "Name|/manga/slug/" entries separated by "\n".
--
-- Three markup generations coexist in the network and the site does NOT tell
-- you which one it runs, so nothing is configured per site: the chapter list
-- and the page images are auto-detected by trying each generation's selector
-- and keeping the first that yields rows. Negative controls verified: the grid
-- selector yields 0 on hash sites and vice versa.
--
-- Chapter ids are the chapter URL as printed on the page (absolute or
-- root-relative); pages() resolves them against the site. Same shape mangapill
-- uses, so no encoding step is needed.
local SITE = host.plugin.param("site_url") or ""
local TITLES = host.plugin.param("titles") or ""
-- Hash-generation labels glue a time-ago tail onto the chapter text with
-- newlines ("Chapter 1\n 1mo ago"); mangalabel splits it so the number
-- survives and the tail becomes release_at.
local mangalabel = require("mangalabel")
local OPTS = { timeout_ms = 30000 }

local function get(u)
  local body, err = host.http.fetch_body(u, OPTS)
  if not body or #body == 0 then
    return nil, "mangacatalog: fetch failed " .. tostring(err)
  end
  return body
end

local function clean(s)
  return host.text.clean(tostring(s or ""))
end

-- Table-generation rows print the label and the date in sibling <td>s while
-- the anchor says only "Read". Never derive the number from the href: the
-- host's first-number fallback then picks the "7" in ww7.readopm.com and every
-- chapter becomes 7. Date layout here is "%b %d, %Y" (Dec 03, 2026).
-- number is nil when the row text carries none ("Bonus Chapter: Sonic"): the
-- date must never be parsed as the chapter number, so the caller keeps the
-- href fallback for those rows.
local function table_row_meta(raw)
  local row = clean(raw)
  local iso = row:match("%a+ %d+, %d+") or row:match("%a+ %d+ %d+") or ""
  local release_at = iso ~= "" and (host.text.date_to_iso(iso) or 0) or 0
  local head = clean(row:match("^(.-)%s+%a+ %d+, %d+") or row)
  head = clean(head:gsub("Read%s*$", ""))
  local num = host.text.chapter_num(head)
  return { number = num, title = head ~= "" and head or ("Chapter " .. tostring(num or 0)), release_at = release_at }
end

-- First real url in an <img> tag: lazy variants win over the data: placeholder.
local function img_url(tag)
  for _, pat in ipairs({ 'data%-src="([^"]+)"', 'srcset="([^",%s]+)', 'src="([^"]+)"' }) do
    local u = tag:match(pat)
    if u and (u:sub(1, 4) == "http" or u:sub(1, 2) == "//") then
      return u
    end
  end
  return nil
end

-- Titles: "Name|path" per line. The path's last segment is the id.
local title_rows = {}
for line in TITLES:gmatch("[^\n]+") do
  local name, path = line:match("^(.-)|(.+)$")
  if name and path then
    local slug = path:gsub("/+$", ""):match("([^/]+)$") or ""
    if slug ~= "" then
      title_rows[#title_rows + 1] = { name = name, slug = slug, path = path }
    end
  end
end

local methods = {}

-- search: no endpoint, the site's own catalogue is the search space (Kotlin
-- behaviour: title substring OR slug substring with spaces -> dashes).
methods.search = function(params)
  local q = params.title or params.query or params.q or ""
  local slug_q = q:gsub("%s+", "-"):lower()
  local items = {}
  for _, row in ipairs(title_rows) do
    if q == "" or row.name:lower():find(q:lower(), 1, true) or row.slug:lower():find(slug_q, 1, true) then
      -- Covers come from detail()'s og:image, memoized per title: the site has
      -- no listing page carrying them, so a search never pays N extra fetches.
      items[#items + 1] = { id = row.slug, name = row.name, cover = host.storage.get("cover:" .. row.slug) or "" }
    end
  end
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end

-- The three chapter-list generations, in detection order.
local CHAP_SELS = {
  "div.w-full > div.bg-bg-secondary > div.grid div.col-span-4 > a", -- tailwind grid
  "section#chapter-list li[data-chapter-entry] a",                  -- hash ids
  "tbody > tr a.btn-primary",                                       -- table
}

-- The three page-image generations, in detection order (js-page first so the
-- alt marker on those same tags cannot win and duplicate them).
local PAGE_SELS = {
  { sel = "img.js-page", marker = "js-page" },
  { sel = "img.pages__img", marker = "pages__img" },
  { sel = 'img[alt*="Page "]', marker = "alt" },
}

-- Detail selectors per generation; all are tried, the first non-empty wins.
local H1_SELS = { "div.container > h1", "div.series-introduction h1", "h2 > span" }
local DESC_SELS = {
  "div.bg-bg-secondary > div.px-6 > div.flex-col", -- grid: "Description <text>"
  "p.series-description",                          -- hash
  "div.card-body > p",                             -- table
}

local function first_of(body, sels, attr)
  for _, sel in ipairs(sels) do
    local vals = attr and (host.html.attr(body, sel, attr) or {}) or (host.html.select(body, sel) or {})
    for _, v in ipairs(vals) do
      if v ~= nil and v ~= "" then
        return v
      end
    end
  end
  return ""
end

methods.detail = function(params)
  local slug = params.id or ""
  local row = nil
  for _, r in ipairs(title_rows) do
    if r.slug == slug then
      row = r
    end
  end
  local url = SITE .. "/manga/" .. slug .. "/"
  if row then
    url = SITE .. row.path
  end
  local body, err = get(url)
  if not body then
    return { ok = false, error = err }
  end

  local desc = clean(first_of(body, DESC_SELS))
  desc = desc:gsub("^Description%s*", "")
  local tags = host.html.select(body, "ul.genre-list a") or {}
  local facts = host.html.select(body, "dl.series-facts dd") or {}
  local cover = body:match('<meta property="og:image" content="([^"]+)"') or ""
  if cover ~= "" then
    host.storage.set("cover:" .. slug, cover) -- search() reads it back
  end
  return {
    ok = true,
    data = {
      id = slug,
      name = clean(first_of(body, H1_SELS)),
      cover = cover,
      status = host.text.normalize_status(facts[1] or ""),
      tags = tags,
      release_at = 0,
      authors = {},
      artists = {},
      description = desc,
      url = url,
    },
  }
end

methods.chapters = function(params)
  local slug = params.id or ""
  local row = nil
  for _, r in ipairs(title_rows) do
    if r.slug == slug then
      row = r
    end
  end
  local url = SITE .. "/manga/" .. slug .. "/"
  if row then
    url = SITE .. row.path
  end
  local body, err = get(url)
  if not body then
    return { ok = false, error = err }
  end

  local sel, hrefs, labels = nil, {}, {}
  for _, s in ipairs(CHAP_SELS) do
    hrefs = host.html.attr(body, s, "href") or {}
    if #hrefs > 0 then
      sel = s
      labels = host.html.select(body, s) or {}
      break
    end
  end
  if sel == nil then
    return { ok = true, data = {} }
  end

  local out, seen = {}, {}
  -- Row text is only usable when it lines up 1:1 with the anchors; a table with
  -- rows lacking a Read button would otherwise shift every number by one.
  local rows = {}
  if sel == "tbody > tr a.btn-primary" then
    local cand = host.html.select(body, "tbody > tr") or {}
    if #cand == #hrefs then
      rows = cand
    end
  end
  for i, href in ipairs(hrefs) do
    local id = href
    if not seen[id] then
      seen[id] = true
      local raw_label = clean(labels[i] or "")
      local label, tail = mangalabel.split(raw_label)
      local meta = sel == "tbody > tr a.btn-primary" and rows[i] and table_row_meta(rows[i]) or nil
      -- Fallback number from the href SLUG, never the whole url: the host's
      -- first-number rule would grab the "7" in ww7.readopm.com.
      local slug = href:match("([^/]+)/*$") or href
      local num = meta and meta.number or host.text.chapter_num(label) or host.text.chapter_num(slug) or 0
      out[#out + 1] = {
        id = id,
        number = tonumber(num) or 0,
        title = meta and meta.title or (label ~= "" and label or ("Chapter " .. tostring(num))),
        release_at = meta and meta.release_at or (tail ~= "" and mangalabel.release_at(tail, host.now()) or 0),
        pages = 0,
      }
    end
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

methods.pages = function(params)
  local url = params.id or params.chapter or ""
  if url == "" then
    return { ok = true, data = {} }
  end
  if url:sub(1, 2) == "//" then
    url = "https:" .. url
  elseif url:sub(1, 1) == "/" then
    url = SITE .. url
  end
  local body, err = get(url)
  if not body then
    return { ok = false, error = err }
  end

  local sel = nil
  for _, cand in ipairs(PAGE_SELS) do
    if #(host.html.attr(body, cand.sel, "src") or {}) > 0 or #(host.html.attr(body, cand.sel, "data-src") or {}) > 0 then
      sel = cand.marker
      break
    end
  end
  if sel == nil then
    return { ok = true, data = {} }
  end

  local out, seen = {}, {}
  for _, tag in ipairs(host.re2.find_all([[<img[^>]*>]], body) or {}) do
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
  return { ok = true, data = out }
end

-- No genre taxonomy on these sites; the stub keeps the search page's
-- /plugin/<id>/genres probe from flagging the plugin as errored.
methods.genres = function()
  return { ok = true, data = {} }
end

local M = {
  search = methods.search,
  detail = methods.detail,
  chapters = methods.chapters,
  pages = methods.pages,
  genres = methods.genres,
}

function M.table_row_meta(raw)
  return table_row_meta(raw)
end

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "mangacatalog: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end

return M
