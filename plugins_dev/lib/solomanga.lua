-- SoloManga theme engine: one shared lib, one manifest per site.
--
-- Site shape (verified live 2026-12-11): single-franchise WordPress blogs. The
-- title page carries the chapter list (no separate chapters page), the chapter
-- page carries the page images. Nothing is JSON: every field is an HTML tag.
--
-- Per-site deltas live in the manifest params (host.plugin.param):
--   site_url, manga_title, chapter_selector, image_hosts (comma separated).
--
-- Page images: the <img> tags are lazy (src is a data: placeholder), so the
-- real url is data-src / data-lazy-src / srcset / src in that order. Blogger
-- and the site's own host are allowed; site chrome (header art, logo, avatar)
-- is dropped by a tag-level denylist -- a container slice is NOT used because
-- the stylesheet for the article appears before the article itself and would
-- drag the header image in (verified: exiled header-background).
local SITE = host.plugin.param("site_url") or ""
local TITLE = host.plugin.param("manga_title") or ""
-- Chapter labels carry a fused time-ago tail ("Chapter 16 months ago" = ch 1
-- + 6 months read as one number); mangalabel splits it so the number
-- survives and the tail becomes release_at.
local mangalabel = require("mangalabel")
-- The title key must be a filesystem-safe slug: the host rejects '/' in a
-- title pair (valid_title_pair), so the old id="/" made every SoloManga title
-- unreachable from /api/detail and /view/manga.
local SLUG = TITLE:lower():gsub("[^%w]+", "-"):gsub("^%-+", ""):gsub("%-+$", "")
local CHAP_SEL = host.plugin.param("chapter_selector") or "#ceo_latest_comics_widget-3 a"
local EXTRA_HOSTS = host.plugin.param("image_hosts") or ""
local OPTS = { timeout_ms = 30000 }
local DENY = { "header-background", "branding", "avatar", "logo", "cropped-" }

-- Kaiji's four arcs reuse chapter numbers; the manifest carries the offsets as
-- "arc:offset,arc:offset". Chapter 0 is the prologue and keeps 0.
local ARC_OFFSETS = {}
for pair in (host.plugin.param("arc_offsets") or ""):gmatch("[^,]+") do
  local arc, off = pair:match("^([^:]+):(%-?%d+%.?%d*)$")
  if arc then
    ARC_OFFSETS[arc] = tonumber(off) or 0
  end
end

local function get(u)
  local body, err = host.http.fetch_body(u, OPTS)
  if not body or #body == 0 then
    return nil, "solomanga: fetch failed " .. tostring(err)
  end
  return body
end

local function clean(s)
  return host.text.clean(tostring(s or ""))
end

-- Host allowlist: blogger (the bulk of the pages), the manifest's extra hosts,
-- and the site's own registrable domain (wN. mirrors serve from the bare host).
local hosts = { "blogger.googleusercontent.com", "bp.blogspot.com" }
for h in EXTRA_HOSTS:gmatch("[^,]+") do
  hosts[#hosts + 1] = host.text.trim(h)
end
if SITE ~= "" then
  local bare = SITE:gsub("^https?://", ""):gsub("/.*$", "")
  local tail = bare:match("([^%.]+%.[^%.]+)$")
  if tail then
    hosts[#hosts + 1] = tail
  end
end

local function allowed(u)
  for _, h in ipairs(hosts) do
    if h ~= "" and u:find(h, 1, true) then
      return true
    end
  end
  return false
end

-- First real url in an <img> tag: data-src, data-lazy-src, first srcset entry,
-- then src. A data: placeholder never wins.
local function img_url(tag)
  for _, pat in ipairs({ 'data%-src="([^"]+)"', 'data%-lazy%-src="([^"]+)"', 'srcset="([^",%s]+)', 'src="([^"]+)"' }) do
    local u = tag:match(pat)
    if u and (u:sub(1, 4) == "http" or u:sub(1, 2) == "//") then
      return u
    end
  end
  return nil
end

local function denied(tag)
  local low = tag:lower()
  for _, d in ipairs(DENY) do
    if low:find(d, 1, true) then
      return true
    end
  end
  return false
end

local methods = {}

-- search: these sites have one title each and no search endpoint. The query is
-- matched against the title the way the Kotlin lib did (substring, ci).
methods.search = function(params)
  local q = params.title or params.query or params.q or ""
  local hit = q == "" or TITLE:lower():find(q:lower(), 1, true) ~= nil
  local items = {}
  if hit then
    -- One title per site, so one extra fetch buys the cover the search grid
    -- needs (the same og:image detail() reads); a failed fetch keeps cover "".
    local cover = ""
    local body = get(SITE .. "/")
    if body then
      cover = body:match('<meta property="og:image" content="([^"]+)"') or ""
    end
    items[1] = { id = SLUG, name = TITLE, cover = cover }
  end
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end

-- detail: one page, both halves of the data (synopsis + cover) are meta tags.
methods.detail = function(params)
  local body, err = get(SITE .. "/")
  if not body then
    return { ok = false, error = err }
  end
  local cover = body:match('<meta property="og:image" content="([^"]+)"') or ""
  local desc = body:match('<meta property="og:description" content="([^"]*)"') or ""
  return {
    ok = true,
    data = {
      id = SLUG,
      -- The manifest title, not a scraped <h1>: these blogs put a nested <a>
      -- inside the header's h1, so the first h1 match is site chrome.
      name = TITLE,
      cover = cover,
      status = "unknown",
      tags = {},
      release_at = 0,
      authors = {},
      artists = {},
      description = clean(desc),
      url = SITE .. "/",
    },
  }
end

-- chapters: the title page already lists them. The anchor text is the source of
-- truth for the number (the slug lies: maid-sama-chapter-59-5 is Chapter 60).
methods.chapters = function(params)
  local body, err = get(SITE .. "/")
  if not body then
    return { ok = false, error = err }
  end
  local anchors = host.html.select(body, CHAP_SEL) or {}
  local hrefs = host.html.attr(body, CHAP_SEL, "href") or {}
  local out, seen = {}, {}
  for i, href in ipairs(hrefs) do
    if href:find("chapter", 1, true) then
      local label = anchors[i] or ""
      local clean_label, tail = mangalabel.split(clean(label))
      local num = host.text.chapter_num(clean_label)
      if num == nil then
        num = host.text.chapter_num(href) or 0
      end
      num = tonumber(num) or 0
      -- Arc offsets (Kaiji): the slug names the arc, the text names the number.
      -- The capture keeps the dash before "chapter", so trim it: the manifest
      -- keys are bare arc slugs (tobaku-hakairoku-kaiji, not ...-kaiji-).
      if next(ARC_OFFSETS) ~= nil then
        local arc = href:match("/manga/(.+%-)chapter%-")
        arc = arc and (arc:gsub("%-$", "")) or nil
        local off = arc and ARC_OFFSETS[arc]
        if off then
          num = num == 0 and 0 or off + num
        end
      end
      local key = href
      if not seen[key] then
        seen[key] = true
        out[#out + 1] = {
          id = href,
          number = num,
          title = clean_label ~= "" and clean_label or ("Chapter " .. tostring(num)),
          release_at = tail ~= "" and mangalabel.release_at(tail, host.now()) or 0,
          pages = 0,
        }
      end
    end
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

-- pages: document-wide scan with an allowlist + tag denylist (see header).
-- A chapter URL can land on a stub post that carries no images and links to the
-- real chapter (TBATE ch1: the list links .../the-beginning-after-the-end-chapter-1/
-- while the pages live at .../beginning-after-the-end-chapter-one/). One bounded
-- retry follows the stub's own chapter link; a second stub is not chased.
local function extract(body)
  local out, seen = {}, {}
  for _, tag in ipairs(host.re2.find_all([[<img[^>]*>]], body) or {}) do
    local whole = tag[1] or ""
    if not denied(whole) then
      local u = img_url(whole)
      if u and allowed(u) and not seen[u] then
        seen[u] = true
        out[#out + 1] = u
      end
    end
  end
  return out
end

methods.pages = function(params)
  local url = params.id or params.chapter or ""
  if url:sub(1, 2) == "//" then
    url = "https:" .. url
  end
  if url:sub(1, 1) == "/" then
    url = SITE .. url
  end
  local body, err = get(url)
  if not body then
    return { ok = false, error = err }
  end
  local out = extract(body)
  if #out == 0 then
    local link = body:match('<a[^>]-href="([^"]*chapter[^"]*)"')
    if link and link ~= url then
      if link:sub(1, 2) == "//" then
        link = "https:" .. link
      elseif link:sub(1, 1) == "/" then
        link = SITE .. link
      end
      local body2 = get(link)
      if body2 then
        out = extract(body2)
      end
    end
  end
  return { ok = true, data = out }
end

-- No genre taxonomy on these blogs; the stub keeps the search page's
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

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "solomanga: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
