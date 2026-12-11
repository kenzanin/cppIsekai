-- Verbatim blocks from plugins_dev/lib/mangahub.lua (chapters + pages), isolated
-- from HTTP so the one coupling that breaks silently is testable hermetically:
-- chapters mints the chapter key (`<slug>:chapter-<n>`) and pages parses it back
-- (split on the FIRST colon, strip the ".0" a float-formatted number leaves).
-- JSON decode hands integral numbers back as floats, so tostring(1) == "1.0".
local function intstr(n)
  if type(n) == "number" and n % 1 == 0 then
    return string.format("%d", n)
  end
  return tostring(n)
end

local function chapters_of(slug, rows)
  local out = {}
  for _, ch in ipairs(type(rows) == "table" and rows or {}) do
    local number = intstr(ch.number)
    local title = ch.title
    if not title or title == "" then
      title = "Chapter " .. tostring(number)
    end
    out[#out + 1] = {
      id = slug .. ":chapter-" .. number,
      number = tonumber(ch.number) or 0,
      title = title,
      release_at = 0,
      pages = 0,
    }
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return out
end

local function split_id(chapterID)
  local m = host.re2.find("^([^:]+):chapter-(.+)$", chapterID)
  if #m < 3 then
    return nil
  end
  local slug, number = m[2], m[3]
  if number:sub(-2) == ".0" then
    number = number:sub(1, -3)
  end
  return { slug = slug, number = number }
end

function handle(req)
  local p = req.params or {}
  if req.method == "chapters_of" then
    return { ok = true, data = chapters_of(p.slug or "", p.rows) }
  end
  if req.method == "split_id" then
    return { ok = true, data = split_id(tostring(p.id or "")) }
  end
  return { ok = false, error = "unknown method " .. tostring(req.method) }
end
