-- Verbatim blocks from plugins_dev/lua/comick/main.lua, isolated from HTTP so
-- the rules that are easy to get wrong are testable hermetically: the int
-- status map, the comic-data blob extraction, the group-upload collapse, and
-- the cursor window slice.
local STATUS = { [1] = "Ongoing", [2] = "Completed", [3] = "Hiatus", [4] = "Cancelled" }

local function status_of(v)
  local n = tonumber(v)
  if n == nil then
    return host.text.normalize_status(tostring(v or ""))
  end
  return host.text.normalize_status(STATUS[n] or "")
end

local function blob_of(html)
  local i = html:find('id="comic-data"', 1, true)
  if not i then
    return nil, "comic-data blob missing"
  end
  local from = html:find(">", i, true)
  local to = from and html:find("</script>", from, true)
  if not (from and to) then
    return nil, "comic-data blob malformed"
  end
  local ok, doc = pcall(json.decode, html:sub(from + 1, to - 1))
  if not ok or type(doc) ~= "table" then
    return nil, "comic-data not JSON"
  end
  return doc
end

local function genre_names(m)
  local out = {}
  for _, g in ipairs(m.md_comic_md_genres or {}) do
    local name = type(g) == "table" and g.md_genres and g.md_genres.name
    if name then
      out[#out + 1] = tostring(name)
    end
  end
  return out
end

-- rows = the chapter-list rows of one or more pages; collapse by chap string.
local function chapters_of(rows, slug, lang)
  local out, seen = {}, {}
  for _, c in ipairs(rows) do
    local chap = c.chap
    if type(c) == "table" and chap ~= nil and c.hid and not seen[tostring(chap)] then
      seen[tostring(chap)] = true
      local num = tonumber(chap) or 0
      local title = host.text.strip_html(tostring(c.title or ""))
      if title == "" then
        title = "Chapter " .. string.format("%g", num)
      end
      out[#out + 1] = {
        id = slug .. "/" .. tostring(c.hid) .. "-chapter-" .. tostring(chap) .. "-" .. tostring(c.lang or lang),
        number = num,
        title = title,
      }
    end
  end
  table.sort(out, function(a, b)
    if a.number ~= b.number then
      return a.number < b.number
    end
    return a.id < b.id
  end)
  return out
end

-- The API ignores limit/page and answers 50 rows plus next_cursor; the plugin
-- walks cursors until the requested window is covered, then slices.
local function window_of(rows, page, limit, has_more)
  local start = (page - 1) * limit + 1
  local items = {}
  for i = start, math.min(start + limit - 1, #rows) do
    items[#items + 1] = rows[i]
  end
  return { items = items, total = #rows, pages = has_more and (page + 1) or page }
end

function handle(req)
  local p = req.params or {}
  if req.method == "status_of" then
    return { ok = true, data = { status = status_of(p.v) } }
  end
  if req.method == "blob_of" then
    local doc, err = blob_of(tostring(p.html or ""))
    if not doc then
      return { ok = false, error = err }
    end
    return {
      ok = true,
      data = {
        title = host.text.strip_html(tostring(doc.title or "")),
        status = status_of(doc.status),
        tags = genre_names(doc),
        cover = tostring(doc.default_thumbnail or ""),
      },
    }
  end
  if req.method == "chapters_of" then
    return { ok = true, data = chapters_of(p.rows or {}, tostring(p.slug or ""), tostring(p.lang or "en")) }
  end
  if req.method == "window_of" then
    return { ok = true, data = window_of(p.rows or {}, tonumber(p.page) or 1, tonumber(p.limit) or 12,
                                         p.has_more == true) }
  end
  return { ok = false, error = "unknown method" }
end
