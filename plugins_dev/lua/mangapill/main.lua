-- mangapill.com: static HTML, no JS needed. Envelope { ok, data | error }.
local host_url = "https://mangapill.com"

local function fetch(url)
  local ok, body = pcall(host.http.fetch_body, url, { timeout_ms = 30000 })
  if not ok or type(body) ~= "string" or #body == 0 then return nil end
  return body
end

local function strip(s)
  s = s:gsub("<[^>]+>", ""):gsub("&nbsp;", " "):gsub("&amp;", "&")
  return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end

local search = function(p)
  local q = tostring(p.q or p.query or p.title or p.name or "")
  host.log.info("mangapill search: q=" .. q .. " keys=" .. tostring(p.name) .. "," .. tostring(p.title) .. "," .. tostring(p.q))
  local body = fetch(string.format("%s/search?q=%s&page=%s", host_url, q:gsub(" ", "+"), tostring(p.page or 1)))
  if not body then return { ok = false, error = "fetch failed" } end
  local items, seen = {}, {}
  for u, img in body:gmatch('href="(/manga/%d+/[^"]+)".-data%-src="([^"]+)"') do
    if not seen[u] then
      seen[u] = true
      local slug = u:match("/manga/(%d+/.+)$")
      table.insert(items, {
        id = u:match("^/manga/(%d+)"),
        slug = slug,        name = strip(slug:gsub("^%d+/", ""):gsub("%-", " ")),
        cover_url = img,
        url = host_url .. u,
      })
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end

local chapters = function(p)
  local body = fetch(host_url .. "/manga/" .. tostring(p.id or p.slug))
  if not body then return { ok = false, error = "fetch failed" } end
  local out = {}
  for u, label in body:gmatch('href="(/chapters/%d+%-%d+/[%w%.%-]+)" title="([^"]*)"') do
    table.insert(out, { id = u, number = tonumber(u:match("%-(%d+)")) or 0, title = strip(label), url = host_url .. u })
  end
  table.sort(out, function(a, b) return a.number > b.number end)
  return { ok = true, data = out }
end

local pages = function(p)
  local body = fetch(host_url .. tostring(p.ch_id or p.chapter or p.id))
  if not body then return { ok = false, error = "fetch failed" } end
  local out, seen = {}, {}
  for u in body:gmatch('(https://[%w%.%-]+/file/mangap/%d+/%d+/%d+%.%w+)') do
    if not seen[u] then seen[u] = true; table.insert(out, u) end
  end
  return { ok = true, data = out }
end

local detail = function(p)
  local body = fetch(host_url .. "/manga/" .. tostring(p.id or p.slug))
  if not body then return { ok = false, error = "fetch failed" } end
  local name = body:match("<title>([^<]+) Chapter list") or body:match("<title>([^<|]+)")
  local desc = body:match('id="description">(.-)</div>') or ""
  local status = body:match("Status%s*</div>%s*<div[^>]*>([^<]+)") or ""
  local cover = body:match('(https://[%w%.%-]+/file/mangapill/i/%d+%.%w+)')
  local tags = {}
  for t in body:gmatch('href="/genres/[^"]*">([^<]+)</a>') do table.insert(tags, strip(t)) end
  return { ok = true, data = { name = strip(name), status = strip(status), description = strip(desc), cover_url = cover, tags = tags } }
end

local M = { search = search, chapters = chapters, pages = pages, detail = detail }

function handle(req)
  local fn = M[req.method]
  if not fn then return { ok = false, error = "mangapill: unknown method " .. tostring(req.method) } end
  return fn(req.params or {})
end
