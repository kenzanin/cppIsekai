-- Verbatim blocks from plugins_dev/lua/toonkotsu/main.lua, isolated from HTTP
-- so the three rules that are easy to get wrong are testable hermetically:
-- the browse window mapping (site pages are fixed 36-row blocks that `limit`
-- only truncates), the alt-release collapse in /api/chapters (duplicates share
-- a number, the canonical row has no `alt`), and page urls derived from the
-- reader page's page count (nothing lists them).
local BLOCK = 36

local function intstr(n)
  return string.format("%d", math.floor(tonumber(n) or 0))
end

local function rsc(html)
  return (html:gsub('\\"', '"'):gsub('\\\\', '\\'))
end

local function window_plan(page, limit)
  local start = (page - 1) * limit
  local first = math.floor(start / BLOCK) + 1
  local last = math.floor((start + limit - 1) / BLOCK) + 1
  return first, last, start - (first - 1) * BLOCK
end

local function chapters_of(rows)
  local out, seen = {}, {}
  for _, c in ipairs(type(rows) == "table" and rows or {}) do
    if type(c) == "table" and c.id then
      local num = tonumber(c.number)
      if num then
        local prev = seen[num]
        if prev == nil or (prev.alt and not c.alt) then
          seen[num] = c
        end
      end
    end
  end
  for num, c in pairs(seen) do
    local title = host.text.strip_html(tostring(c.title or ""))
    if title == "" then
      title = "Chapter " .. tostring(num)
    end
    out[#out + 1] = {
      id = tostring(c.id),
      number = num,
      title = title,
      release_at = tonumber(host.text.date_epoch(tostring(c.date or ""))) or 0,
      pages = tonumber(c.pages) or 0,
    }
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return out
end

local function pages_of(cid, count)
  local out = {}
  for i = 0, count - 1 do
    out[#out + 1] = "https://img.toonkotsu.com/api/page/" .. cid .. "/data/" .. intstr(i)
  end
  return out
end

-- page count from a reader page (fixture: sample_read.html)
local function page_count_of(html)
  local blob = host.text.json_blob(rsc(html), '"chapter":')
  if not blob then
    return nil
  end
  local ok, ch = pcall(json.decode, blob)
  if not ok or type(ch) ~= "table" then
    return nil
  end
  return tonumber(ch.pages)
end

function handle(req)
  local p = req.params or {}
  if req.method == "window_of" then
    return { ok = true, data = { plan = { window_plan(tonumber(p.page) or 1, tonumber(p.limit) or 12) } } }
  end
  if req.method == "chapters_of" then
    return { ok = true, data = chapters_of(p.rows) }
  end
  if req.method == "pages_of" then
    return { ok = true, data = pages_of(tostring(p.cid or ""), tonumber(p.count) or 0) }
  end
  if req.method == "page_count_of" then
    return { ok = true, data = { count = page_count_of(tostring(p.html or "")) } }
  end
  return { ok = false, error = "toonkotsu: unknown method " .. tostring(req.method) }
end
