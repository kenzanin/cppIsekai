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

function handle(req)
  local p = req.params or {}
  if req.method == "names_of" then
    return { ok = true, data = { names = names_of(p.raw) } }
  end
  if req.method == "chapters_of" then
    return { ok = true, data = chapters_of(p.rows or {}) }
  end
  return { ok = false, error = "unknown method" }
end
