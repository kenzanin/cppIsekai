-- Verbatim blocks from plugins_dev/lua/webnex/main.lua, isolated from HTTP so
-- the rules that are easy to get wrong are testable on real captured markup:
-- cover-grid cards, series badges (status + year), chapter rows paged 50 at a
-- time with one row per uploading group, and the pages JSON endpoint.
local SITE = "https://webnex.cc"
local SITE_PAGE = 36

local function find1(s, pattern)
  return host.re2.capture(pattern, tostring(s or ""))
end

local function strip(s)
  return (host.text.strip_html(tostring(s or "")):gsub("%s+", " "))
end

local function abs(u)
  return host.url_abs(SITE, tostring(u or ""))
end

local function cards(body)
  local items = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li class="card-item">(.*?)</li>]], body)) do
    local block = m[2]
    local slug = find1(block, [[href="/manga/([^"?#]+)]])
    if slug then
      local name = strip(find1(block, [[(?s)<h3 class="card-title">(.*?)</h3>]]))
      items[#items + 1] = {
        id = slug,
        name = (name ~= "" and name or slug),
        cover = abs(find1(block, [[<img src="([^"]+)"]])),
        url = SITE .. "/manga/" .. slug,
      }
    end
  end
  return items
end

-- Host page window -> the site pages that cover it (the site pages by 36).
local function window_of(page, limit)
  local first = (page - 1) * limit + 1
  local last = page * limit
  return first, last, math.ceil(first / SITE_PAGE), math.ceil(last / SITE_PAGE)
end

local function slice_of(items, start, limit)
  local out = {}
  for i = start, math.min(start + limit - 1, #items) do
    if items[i] ~= nil then
      out[#out + 1] = items[i]
    end
  end
  return out
end

local STATUS = { Ongoing = true, Completed = true, Hiatus = true, Dropped = true, Upcoming = true }

local function badge_facts(badges)
  local status, year = "", 0
  for _, m in ipairs(host.re2.find_all([[(?s)<li[^>]*>(.*?)</li>]], badges)) do
    local norm = host.text.normalize_status(strip(m[2]))
    if status == "" and STATUS[norm] then
      status = norm
    end
  end
  year = tonumber(find1(badges, [[from=([0-9]{4})]])) or 0
  return status, year
end

local function ch_rows(body)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li class="ch-row">(.*?)</li>]], body)) do
    local block = m[2]
    local href = find1(block, [[href="/read/([^"?]+)]])
    if href then
      local label = strip(find1(block, [[visually-hidden">Chapter </span>([^<]+)]]))
      out[#out + 1] = {
        id = href,
        number = tonumber(label) or 0,
        label = label,
        release_at = tonumber(host.text.date_epoch(tostring(find1(block, [[dateTime="([^"]+)"]])))) or 0,
        url = SITE .. "/read/" .. href,
      }
    end
  end
  return out
end

local function dedupe(rows)
  local out, seen = {}, {}
  for _, c in ipairs(rows) do
    local key = c.number > 0 and tostring(c.number) or c.id
    if not seen[key] then
      seen[key] = true
      local label = c.label or ""
      out[#out + 1] = {
        id = c.id,
        number = c.number,
        title = (label ~= "" and ("Chapter " .. label) or "Chapter"),
        release_at = c.release_at,
      }
    end
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return out
end

local function pages_of(text)
  local okj, doc = pcall(json.decode, text)
  if not okj or type(doc) ~= "table" then
    return nil
  end
  local out = {}
  for _, u in ipairs(doc.pages or {}) do
    if type(u) == "string" and u ~= "" then
      out[#out + 1] = abs(u)
    end
  end
  return out
end

function handle(req)
  local p = req.params or {}
  if req.method == "cards" then
    return { ok = true, data = { items = cards(p.html or "") } }
  end
  if req.method == "badge_facts" then
    local status, year = badge_facts(p.html or "")
    return { ok = true, data = { status = status, year = year } }
  end
  if req.method == "chapters_of" then
    return { ok = true, data = dedupe(ch_rows(p.html or "")) }
  end
  if req.method == "pages_of" then
    local out = pages_of(p.text or "")
    if not out then
      return { ok = false, error = "invalid pages JSON" }
    end
    return { ok = true, data = out }
  end
  if req.method == "window_of" then
    local first, last, sp1, sp2 = window_of(tonumber(p.page) or 1, tonumber(p.limit) or 12)
    return { ok = true, data = { first = first, last = last, sp1 = sp1, sp2 = sp2 } }
  end
  if req.method == "slice_of" then
    local items = {}
    for i = 1, tonumber(p.n) or 0 do
      items[i] = { id = "i" .. i }
    end
    return { ok = true, data = slice_of(items, tonumber(p.start) or 1, tonumber(p.limit) or 12) }
  end
  return { ok = false, error = "unknown method" }
end
