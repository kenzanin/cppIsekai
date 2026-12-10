-- Verbatim blocks from plugins_dev/lua/mangadot/main.lua, isolated from HTTP
-- so the two rules that are easy to get wrong are testable hermetically:
-- authors/artists arrive as JSON-encoded strings, and chapters/list carries
-- one row per group upload (duplicates by chapter_number must collapse).
local function names_of(raw)
  if type(raw) == "table" then
    return raw
  end
  if type(raw) ~= "string" or raw == "" then
    return {}
  end
  local ok, arr = pcall(json.decode, raw)
  if ok and type(arr) == "table" then
    return arr
  end
  return {}
end

local chapters_of = function(rows)
  local out, seen = {}, {}
  for _, c in ipairs(rows) do
    if type(c) == "table" and c.id then
      local num = tonumber(c.chapter_number) or 0
      local key = tostring(c.chapter_number)
      if not seen[key] then
        seen[key] = true
        local title = tostring(c.chapter_title or "")
        if title == "" then
          title = "Chapter " .. string.format("%g", num)
        end
        out[#out + 1] = { id = tostring(c.id), number = num, title = title }
      end
    end
  end
  table.sort(out, function(a, b)
    return a.number < b.number
  end)
  return out
end

-- search_params builds the site's query string; total_of picks total_results.
local search_params = function(p)
  local page = math.max(1, tonumber(p.page) or 1)
  return "search=" .. host.url_encode(tostring(p.q or ""))
      .. "&limit=" .. string.format("%d", tonumber(p.limit) or 28)
      .. "&page=" .. string.format("%d", page)
end

local total_of = function(pg, n)
  return (type(pg) == "table" and tonumber(pg.total_results)) or n
end

function handle(req)
  local p = req.params or {}
  if req.method == "names_of" then
    return { ok = true, data = { names = names_of(p.raw) } }
  end
  if req.method == "chapters_of" then
    return { ok = true, data = chapters_of(p.rows or {}) }
  end
  if req.method == "search_params" then
    return { ok = true, data = { params = search_params(p) } }
  end
  if req.method == "total_of" then
    return { ok = true, data = { total = total_of(p.pg, tonumber(p.n) or 0) } }
  end
  return { ok = false, error = "unknown method" }
end
