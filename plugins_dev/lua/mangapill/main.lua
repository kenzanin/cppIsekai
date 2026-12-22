-- mangapill.com: static HTML, no JS needed. Envelope { ok, data | error }.
local host_url = "https://mangapill.com"

local function fetch(url, opts)
  local timeout = opts and opts.timeout_ms or 30000
  local no_retry = opts and opts.no_retry or true
  local ok, body = pcall(host.http.fetch_body, url, { timeout_ms = timeout, no_retry = no_retry })
  if not ok or type(body) ~= "string" or #body == 0 then return nil end
  return body
end

local function strip(s) return host.text.strip_html(tostring(s or "")) end

local search = function(p)
  local q = tostring(p.q or p.query or p.title or p.name or "")
  host.log.info("mangapill search: q=" .. q .. " keys=" .. tostring(p.name) .. "," .. tostring(p.title) .. "," .. tostring(p.q))
  local body = fetch(string.format("%s/search?q=%s&page=%s", host_url, q:gsub(" ", "+"), tostring(p.page or 1)))
  if not body then return { ok = false, error = "fetch failed" } end
  -- each card has two anchors (cover + title) sharing one href, so an href-then-
  -- data-src match pairs a card's link with the NEXT card's cover (grid looks
  -- shifted by one): pair the ordered slug list with the ordered cover list.
  local items, ids, covers = {}, {}, {}
  for u in body:gmatch('href="(/manga/%d+/[^"]+)"') do
    if ids[#ids] ~= u then ids[#ids + 1] = u end
  end
  for img in body:gmatch('data%-src="([^"]+)"') do covers[#covers + 1] = img end
  for i, u in ipairs(ids) do
    local slug = u:match("/manga/(%d+/.+)$")
    items[i] = {
      id = u:match("^/manga/(%d+)"),
      slug = slug,        name = strip(slug:gsub("^%d+/", ""):gsub("%-", " ")),
      cover = covers[i] or "",
      url = host_url .. u,
    }
  end
  return { ok = true, data = { items = items, total = #items } }
end

local chapters = function(p)
  local body = fetch(host_url .. "/manga/" .. tostring(p.id or p.slug))
  if not body then return { ok = false, error = "fetch failed" } end
  local out = {}
  for u, label in body:gmatch('href="(/chapters/%d+%-%d+/[%w%.%-]+)" title="([^"]*)"') do
    -- mid-URL segment is the site's internal chapter id, not the number:
    -- read the trailing -chapter-N instead.
    local num = u:match("%-chapter%-(%d+%.?%d*)") or label:match("[Cc]hapter%s*(%d+%.?%d*)")
    table.insert(out, { id = u, number = tonumber(num) or 0, title = strip(label), url = host_url .. u })
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return { ok = true, data = out }
end

local pages = function(p)
  local body = fetch(host_url .. tostring(p.ch_id or p.chapter or p.id))
  if not body then return { ok = false, error = "fetch failed" } end
  local out, seen = {}, {}
  -- page urls carry a uuid dir now (2026/40/10355/10001000/<uuid>/1.jpeg): read the
  -- lazy-loaded js-page attribute instead of guessing the path shape.
  for u in body:gmatch('class="js%-page"[^>]-data%-src="([^"]+)"') do
    if not seen[u] then seen[u] = true; table.insert(out, u) end
  end
  return { ok = true, data = out }
end

local detail = function(p)
  local body = fetch(host_url .. "/manga/" .. tostring(p.id or p.slug))
  if not body then return { ok = false, error = "fetch failed" } end
  local name = body:match("<title>([^<]+) Chapter list") or body:match("<title>([^<|]+)")
  if name then name = name:gsub(" %- Mangapill", "") end
  local desc = body:match('id="description">(.-)</div>') or ""
  local status = body:match("Status%s*</div>%s*<div[^>]*>([^<]+)") or ""
  local cover = body:match('(https://[%w%.%-]+/file/mangapill/i/%d+%.%w+)')
  local tags = {}
  for t in body:gmatch('href="/genres/[^"]*">([^<]+)</a>') do table.insert(tags, strip(t)) end
  return { ok = true, data = { name = strip(name), status = host.text.normalize_status(status), description = strip(desc), cover = cover, tags = tags } }
end

local M = { search = search, chapters = chapters, pages = pages, detail = detail }

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "mangapill: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
