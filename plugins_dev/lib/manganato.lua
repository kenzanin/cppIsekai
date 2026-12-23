-- MangaNato family engine: one shared lib, one thin manifest-plugin per site.
--
-- Sites: manganato.gg, mangabats.com, nelomanga.net (same template, same REST).
-- Shape (verified live 2026-12-12): detail + pages + chapters REST answer plain
-- curl on manganato/mangabats; nelomanga CF-challenges the HTML paths while its
-- chapters REST stays clean. Search is CF-shaped on all three hosts (403 via
-- curl), so fetch falls back to the daemon's real-Chrome backend like the
-- mangakakalot plugin. Page images live on 2xstorage.com (curl clean, referer
-- = the site host).
--
-- Per-site deltas live in the manifest params (host.plugin.param): site_url.

local SITE = host.plugin.param("site_url") or ""
-- manganato.gg CF-blocks /search/story even for a cleared browser session; its
-- catalog slugs are identical across the family, so search can point at a
-- sibling host that answers. Detail/chapters/pages stay on SITE.
local SEARCH_SITE = host.plugin.param("search_site") or SITE
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local MAXCH = 2000 -- ponytail: chapter-cap ceiling; API paginates 50/page

local function strip(s) return host.text.strip_html(tostring(s or "")) end

-- CF interstitials arrive as a 403 body, not an error: treat them as a miss so
-- page() falls through to the browser instead of parsing the challenge page.
local function is_challenge(body)
  return body:find("Just a moment", 1, true) ~= nil
    or body:find("Tunggu sebentar", 1, true) ~= nil
    or body:find("challenge-platform", 1, true) ~= nil
end

-- Referer must match the host being fetched: a sibling-host page (search_site)
-- with the wrong site referer is what CF flags.
local function origin(url)
  return url:match("^(https?://[^/]+)") or SITE
end

local function curl(url)
  -- wreq occasionally reports SendRequest after a 200 on nelomanga (stream
  -- teardown); one retry covers it without a browser round-trip.
  for _ = 1, 2 do
    local ok, body = pcall(host.http.fetch_body, url,
      { timeout_ms = 30000, user_agent = UA, headers = { Referer = origin(url) .. "/" } })
    if ok and type(body) == "string" and #body > 0 and not is_challenge(body) then
      return body
    end
  end
  return nil
end

local function browser(url)
  if not host.browser.call("goto", { url = url }) then return nil end
  -- CF interstitials are localized: "Just a moment..." / "Tunggu sebentar..."
  -- a non-interactive CF challenge on this family clears in ~40-90s, so the
  -- wait window is generous; the reply is cached, so this cost is one-time.
  host.browser.call("wait", { expression = "!/moment|tunggu/i.test(document.title)", timeout_ms = 90000 })
  host.browser.call("wait", { expression = "document.readyState == 'complete'", timeout_ms = 20000 })
  local h = host.browser.call("evaluate", { script = "document.documentElement.outerHTML" })
  if type(h) == "string" and #h > 0 then return h end
  return nil
end

local function page(url) return curl(url) or browser(url) end

-- slug-derived CDN thumb, so search/detail markup needs no cover parse
local function cover(slug) return "https://img-r1.2xstorage.com/thumb/" .. slug .. ".webp" end

-- Search results are the story_name anchors; the same page also carries
-- sidebar "recommended" cards whose href/title would pollute the list, so the
-- generic href+title shape is only a fallback for hosts that omit story_name.
local function parse_search(body)
  local items, seen = {}, {}
  local function add(href, title)
    local slug = href:match("/manga/([^/?#\"]+)")
    if slug and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = { id = slug, name = strip(title), cover = cover(slug), url = SITE .. "/manga/" .. slug }
    end
  end
  for href, name in body:gmatch('<h3 class="story_name">%s*<a href="([^"]+)"[^>]*>([^<]+)</a>') do
    add(href, name)
  end
  if #items == 0 then
    for href, title in body:gmatch('<a[^>]-href="([^"]-/manga/[^"?#]+)"[^>]-title="([^"]+)"') do
      add(href, title)
    end
  end
  return items
end

local search = function(p)
  local q = tostring(p.q or p.query or p.title or p.name or "")
  if q == "" then return { ok = true, data = { items = {}, total = 0 } } end
  local page_num = math.max(1, tonumber(p.page) or 1)
  local suffix = page_num > 1 and "/page/" .. page_num or "/"
  local body = page(SEARCH_SITE .. "/search/story/" .. q:gsub("%s+", "_") .. suffix)
  if not body then return { ok = false, error = "manganato: search fetch failed" } end
  local items = parse_search(body)
  return { ok = true, data = { items = items, total = #items } }
end

local detail = function(p)
  local slug = tostring(p.id or p.slug)
  if slug == "" then return { ok = false, error = "manganato: no id" } end
  local body = page(SITE .. "/manga/" .. slug)
  if not body then return { ok = false, error = "manganato: detail fetch failed" } end
  local info = body:match('<ul class="manga%-info%-text">(.-)</ul>') or body
  local function row(label) return strip(info:match("<li>[^<]*" .. label .. "%s*:%s*([^<]-)</li>") or "") end
  local tags = {}
  local genres = info:match('<li class="genres">(.-)</li>') or body:match('class="panel%-category">(.-)</div>') or ""
  for name in genres:gmatch("<a[^>]*>([^<]+)</a>") do tags[#tags + 1] = strip(name) end
  local desc = body:match('id="panel%-story%-description"[^>]*>(.-)</div>')
    or body:match('id="contentBox"[^>]*>(.-)</div>') or ""
  return { ok = true, data = {
    id = slug,
    name = strip(info:match("<h1>([^<]+)</h1>") or slug:gsub("%-", " ")),
    status = host.text.normalize_status(row("Status")),
    author = row("Author%(s%)"),
    cover = body:match('class="manga%-info%-pic".-src="([^"]+)"') or cover(slug),
    description = strip(desc),
    tags = tags,
  } }
end

local chapters = function(p)
  local slug = tostring(p.id or p.slug)
  if slug == "" then return { ok = false, error = "manganato: no id" } end
  local out, offset = {}, 0
  while #out < MAXCH do
    local body = curl(SITE .. "/api/manga/" .. slug .. "/chapters?offset=" .. offset)
    if not body then
      if offset == 0 then return { ok = false, error = "manganato: chapters fetch failed" } end
      break
    end
    local ok, resp = pcall(json.decode, body)
    local list = ok and type(resp) == "table" and resp.data and resp.data.chapters
    if type(list) ~= "table" or #list == 0 then break end
    for _, c in ipairs(list) do
      if c.chapter_slug then
        out[#out + 1] = {
          id = slug .. "/" .. c.chapter_slug,
          number = tonumber(c.chapter_num) or 0,
          title = strip(c.chapter_name),
          url = SITE .. "/manga/" .. slug .. "/" .. c.chapter_slug,
        }
      end
    end
    local more = ok and type(resp) == "table" and resp.data.pagination
    if not (more and more.has_more) then break end
    offset = offset + (tonumber(more.limit) or 50)
  end
  table.sort(out, function(a, b) return (a.number or 0) < (b.number or 0) end)
  return { ok = true, data = out }
end

local pages = function(p)
  local cid = tostring(p.id or p.chapter)
  if cid == "" then return { ok = false, error = "manganato: no chapter id" } end
  local body = page(SITE .. "/manga/" .. cid)
  if not body then return { ok = false, error = "manganato: pages fetch failed" } end
  local reader = body:match('<div class="container%-chapter%-reader">(.-)</div>') or body
  local out, seen = {}, {}
  -- Each <img> carries the primary src plus an onerror fallback on a second
  -- 2xstorage host; dedupe by the page path so both spellings collapse.
  for src in reader:gmatch("['\"](https?://[%w%-%.]*2xstorage%.com/[^'\"%s]+)['\"]") do
    local path = src:match("2xstorage%.com/(.+)$")
    if path and not path:find("^thumb/") and not seen[path] then
      seen[path] = true
      out[#out + 1] = { url = src }
    end
  end
  if #out == 0 then return { ok = false, error = "manganato: no pages found" } end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "manganato: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
