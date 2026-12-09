local c = require("common")
local BASE = c.BASE
local CDN = c.CDN
local HEADERS = c.HEADERS
local GENRE_SLUGS = c.GENRE_SLUGS
local normalize_status = c.normalize_status
local image_url = c.image_url
local get_json = c.get_json
local epoch_ms = c.epoch_ms
local strip_html = c.strip_html
return function(params)
  local mangaID, chapterID = (params.id or ""):match("^([^:]+):(.+)$")
  if not mangaID or not chapterID then
    return { ok = false, error = "atsumaru: chapter id must be mangaId:chapterId, got " .. tostring(params.id) }
  end
  local data, err = get_json(
    BASE .. "/api/read/chapter?mangaId=" .. host.url_encode(mangaID) .. "&chapterId=" .. host.url_encode(chapterID)
  )
  if err ~= nil then
    return { ok = false, error = err }
  end
  local read = type(data) == "table" and data.readChapter
  local list = type(read) == "table" and read.pages or nil
  -- Page order: the file stem, not `number`. atsu.moe names pages 0.webp,
  -- 1.webp, ... in reading order but assigns `number` from the payload index,
  -- so a payload whose array is shuffled still carries number = 0,1,2,... and
  -- sorting by it scrambles the chapter (rows are stored once and served
  -- verbatim). Hash-named releases (avif) have no stem to read, so those keep
  -- the payload order the site itself renders.
  local rows = {}
  local all_numbered = true
  for i, p in ipairs(type(list) == "table" and list or {}) do
    local url = image_url(type(p) == "table" and p.image or nil)
    if url ~= "" then
      local n = type(p) == "table" and tonumber(p.number)
      -- Basename only: a hash name that ends in a digit must not read as a page
      -- stem, and bare file names carry no slash.
      local stem = url:match("([^/]+)$"):match("^(%d+)%.[%w]+$")
      if stem == nil then
        all_numbered = false
      end
      rows[#rows + 1] = { n = n or i, i = i, stem = tonumber(stem), url = url }
    end
  end
  -- table.sort is not stable: the payload index breaks ties so the same
  -- payload always answers the same order.
  table.sort(rows, function(a, b)
    local ka = all_numbered and a.stem or a.n
    local kb = all_numbered and b.stem or b.n
    if ka == kb then
      return a.i < b.i
    end
    return ka < kb
  end)
  local out = {}
  for i, r in ipairs(rows) do
    out[i] = r.url
  end
  if #out == 0 then
    return { ok = false, error = "atsumaru: no pages" }
  end
  return { ok = true, data = out }
end
