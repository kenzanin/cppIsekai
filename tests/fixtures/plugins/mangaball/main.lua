-- Verbatim blocks from plugins_dev/lua/mangaball/main.lua, isolated from HTTP so
-- the three rules that are easy to get wrong are testable hermetically: the
-- cover path fold (upstream stores "\" separators), the bare-year -> unix
-- seconds conversion (the sandbox has no os.time), and the tag-id mapping
-- (names and slugs both filter to total=0; only ids work).
local COVER_HOST = "https://bulbasaur.poke-black-and-white.net/covers/"

local function trim(s)
  return host.text.trim(tostring(s or ""))
end

local function year_epoch(y)
  if not y or y < 1900 or y > 2200 then
    return 0
  end
  local m, d = 1, 1
  local yy = y - (m <= 2 and 1 or 0)
  local era = math.floor(yy / 400)
  local yoe = yy - era * 400
  local doy = math.floor((153 * (m + (m > 2 and -3 or 9)) + 2) / 5) + d - 1
  local doe = yoe * 365 + math.floor(yoe / 4) - math.floor(yoe / 100) + doy
  return (era * 146097 + doe - 719468) * 86400
end

local function cover_url(img)
  if type(img) ~= "table" then
    return ""
  end
  local cover = img.cover
  local path = type(cover) == "table" and (cover.path or cover.name) or nil
  if path and path ~= "" then
    path = tostring(path):gsub("\\", "/")
    if path:match("^https?://") then
      return path
    end
    return COVER_HOST .. path
  end
  return tostring(img.cdn_mangadex or "")
end

local function names_of(list)
  local out, seen = {}, {}
  for _, v in ipairs(type(list) == "table" and list or {}) do
    if type(v) == "table" and v.name and not seen[v.name] then
      seen[v.name] = true
      out[#out + 1] = v.name
    end
  end
  return out
end

local GENRE_IDS, GENRE_NAMES

local function genre_table(groups)
  local genres = type(groups) == "table" and groups.genre
  local ids, names = {}, {}
  for _, t in ipairs(type(genres) == "table" and genres or {}) do
    if type(t) == "table" and t.id and t.name then
      ids[t.name:lower()] = t.id
      names[#names + 1] = t.name
    end
  end
  if #names == 0 then
    return nil, "mangaball: no genre list"
  end
  table.sort(names)
  GENRE_IDS, GENRE_NAMES = ids, names
  return ids
end

local function tag_ids(raw, ids)
  if type(raw) == "table" then
    raw = table.concat(raw, ",")
  end
  raw = tostring(raw or "")
  if raw == "" then
    return {}
  end
  local out = {}
  for name in raw:gmatch("[^,]+") do
    local id = ids[trim(name):lower()]
    if id then
      out[#out + 1] = id
    end
  end
  return out
end

function handle(req)
  local p = req.params or {}
  if req.method == "year_epoch" then
    return { ok = true, data = { epoch = year_epoch(tonumber(p.year)) } }
  end
  if req.method == "cover" then
    return { ok = true, data = { url = cover_url(p.image) } }
  end
  if req.method == "names" then
    return { ok = true, data = names_of(p.list) }
  end
  if req.method == "genre_ids" then
    local ids = genre_table(p.groups)
    if not ids then
      return { ok = false, error = "mangaball: no genre list" }
    end
    local out = {}
    for name in tostring(p.tags or ""):gmatch("[^,]+") do
      local id = ids[trim(name):lower()]
      if id then
        out[#out + 1] = id
      end
    end
    return { ok = true, data = { ids = out, names = GENRE_NAMES } }
  end
  return { ok = false, error = "unknown method" }
end
