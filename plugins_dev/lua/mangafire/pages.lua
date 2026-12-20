local c = require("common")
local api_get = c.api_get
local sanitize_title = c.sanitize_title
local strip_html = c.strip_html
local normalize_status = c.normalize_status
local GENRE_IDS = c.GENRE_IDS
local cover_of = c.cover_of
return function(params)
  local chapter_id = params.id or ""
  if chapter_id == "" then
    return { ok = false, error = "mangafire: missing id" }
  end
  local body, err = api_get("/api/v2/chapters/" .. chapter_id, nil)
  if err ~= nil then
    return { ok = false, error = err }
  end
  local raw = type(body) == "table" and type(body.data) == "table" and body.data.pages
  local list = type(raw) == "table" and (raw.items or raw) or {}
  if #list == 0 then
    return { ok = false, error = "mangafire: no pages for chapter " .. chapter_id }
  end
  local out = {}
  for _, p in ipairs(list) do
    local u = type(p) == "table" and p.url
    if type(u) == "string" and u ~= "" then
      out[#out + 1] = u
    end
  end
  if #out == 0 then
    return { ok = false, error = "mangafire: no usable page urls" }
  end
  return { ok = true, data = out }
end
