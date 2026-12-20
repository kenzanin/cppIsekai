local c = require("common")
local api_get = c.api_get
local sanitize_title = c.sanitize_title
local strip_html = c.strip_html
local normalize_status = c.normalize_status
local GENRE_IDS = c.GENRE_IDS
local cover_of = c.cover_of
return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local req = { limit = "50", page = tostring(page) }
  -- keyword has to be left out entirely when nothing was typed: an empty value
  -- changes the parameter set the VRF signature is checked against and the API 403s.
  if q ~= "" then
    req.keyword = q
  end
  local tags = params.tags or {}
  if type(tags) == "string" then
    local list = {}
    for name in tags:gmatch("[^,]+") do
      list[#list + 1] = (name:gsub("^%s+", ""):gsub("%s+$", ""))
    end
    tags = list
  end
  if type(tags) == "table" and #tags > 0 then
    local ids = {}
    for _, name in ipairs(tags) do
      local id = GENRE_IDS[name]
      if id then
        ids[#ids + 1] = id
      end
    end
    if #ids > 0 then
      req["genres_in[]"] = ids
      req.genres_mode = "and"
    end
  end
  local body, err = api_get("/api/v2/titles", req)
  if err ~= nil then
    return { ok = false, error = err }
  end
  local items = {}
  local list = type(body.data) == "table" and (body.data.items or body.data) or body.items or {}
  for _, it in ipairs(list) do
    if type(it) == "table" and it.id then
      items[#items + 1] = { id = it.id, name = sanitize_title(it.title), cover = cover_of(it.poster) }
    end
  end
  local meta = body.meta or (type(body.data) == "table" and body.data.meta) or {}
  local total = tonumber(meta.total) or tonumber(meta.count) or #items
  return { ok = true, data = { items = items, total = total } }
end
