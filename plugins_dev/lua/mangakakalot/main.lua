-- mangakakalot.gg: the .com/.to family is gone (301 -> parked domain), .gg is
-- the live host. Cloudflare only challenges the HTML paths (/manga/*,
-- /search/*); the root page and /api/* answer plain curl. So fetch() tries
-- curl and falls back to the host's real-Chrome backend, which solves the
-- challenge and hands back ready DOM. Chapter pages live on mangagoku (curl
-- clean) and images on img-r1.2xstorage.com (curl clean with a referer).
local SITE = "https://www.mangakakalot.gg"
local CHSITE = "https://www.mangagoku.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local MAXCH = 2000 -- ponytail: chapter-cap ceiling; the API returns all in one shot

local function strip(s)
  s = tostring(s or ""):gsub("<[^>]*>", "")
  s = s:gsub("&nbsp;", " "):gsub("&amp;", "&"):gsub("&quot;", '"'):gsub("&#39;", "'"):gsub("&lt;", "<"):gsub("&gt;", ">")
  return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end

local function curl(url)
  local ok, body = pcall(host.http.fetch_body, url,
    { timeout_ms = 30000, user_agent = UA, headers = { Referer = SITE .. "/" } })
  if ok and type(body) == "string" and #body > 0 then return body end
  return nil
end

local function browser(url)
  if not host.browser.call("goto", { url = url }) then return nil end
  host.browser.call("wait", { expression = "!document.title.includes('Just a moment')", timeout_ms = 45000 })
  host.browser.call("wait", { expression = "document.readyState == 'complete'", timeout_ms = 20000 })
  local h = host.browser.call("evaluate", { script = "document.documentElement.outerHTML" })
  if type(h) == "string" and #h > 0 then return h end
  return nil
end

local function page(url) return curl(url) or browser(url) end

-- thumbnails are slug-derived on the CDN, so the list markup needs no cover parse
local function cover(slug) return "https://img-r1.2xstorage.com/thumb/" .. slug .. ".webp" end

local search = function(p)
  local q = tostring(p.q or p.query or p.title or p.name or "")
  if q == "" then return { ok = true, data = { items = {}, total = 0 } } end
  local body = page(SITE .. "/search/story/" .. q:gsub("%s+", "_"))
  if not body then return { ok = false, error = "mangakakalot: search fetch failed" } end
  local items, seen = {}, {}
  for href, name in body:gmatch('<h3 class="story_name">%s*<a href="([^"]+)"[^>]*>([^<]+)</a>') do
    local slug = href:match("/manga/([^/?#\"]+)")
    if slug and not seen[slug] then
      seen[slug] = true
      items[#items + 1] = { id = slug, name = strip(name), cover = cover(slug), url = href }
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end

local detail = function(p)
  local slug = tostring(p.id or p.slug)
  if slug == "" then return { ok = false, error = "mangakakalot: no id" } end
  local body = page(SITE .. "/manga/" .. slug)
  if not body then return { ok = false, error = "mangakakalot: detail fetch failed" } end
  local info = body:match('<ul class="manga%-info%-text">(.-)</ul>') or body
  local function row(label) return strip(info:match("<li>[^<]*" .. label .. "%s*:%s*([^<]-)</li>") or "") end
  local tags = {}
  local genres = info:match('<li class="genres">(.-)</li>') or ""
  for name in genres:gmatch("<a[^>]*>([^<]+)</a>") do tags[#tags + 1] = strip(name) end
  local desc = body:match('id="contentBox"[^>]*>(.-)</div>') or ""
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
  if slug == "" then return { ok = false, error = "mangakakalot: no id" } end
  local body = curl(SITE .. "/api/manga/" .. slug .. "/chapters")
  if not body then return { ok = false, error = "mangakakalot: chapters fetch failed" } end
  local ok, resp = pcall(json.decode, body)
  local list = ok and type(resp) == "table" and resp.data and resp.data.chapters
  if type(list) ~= "table" then return { ok = false, error = "mangakakalot: bad chapters json" } end
  local out = {}
  for _, c in ipairs(list) do
    if #out >= MAXCH then break end
    if c.chapter_slug then
      out[#out + 1] = {
        id = slug .. "/" .. c.chapter_slug,
        number = tonumber(c.chapter_num) or 0,
        title = strip(c.chapter_name),
        url = CHSITE .. "/manga/" .. slug .. "/" .. c.chapter_slug,
      }
    end
  end
  table.sort(out, function(a, b) return (a.number or 0) > (b.number or 0) end)
  return { ok = true, data = out }
end

local pages = function(p)
  local cid = tostring(p.id or p.chapter)
  if cid == "" then return { ok = false, error = "mangakakalot: no chapter id" } end
  local body = page(CHSITE .. "/manga/" .. cid)
  if not body then return { ok = false, error = "mangakakalot: pages fetch failed" } end
  local out, seen = {}, {}
  for src in body:gmatch('<img[^>]-src="(https://img%-r%d%.2xstorage%.com/[^"]+)"') do
    if not src:find("/thumb/", 1, true) and not seen[src] then
      seen[src] = true
      out[#out + 1] = { url = src }
    end
  end
  if #out == 0 then return { ok = false, error = "mangakakalot: no pages found" } end
  return { ok = true, data = out }
end

local M = { search = search, detail = detail, chapters = chapters, pages = pages }

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "mangakakalot: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
