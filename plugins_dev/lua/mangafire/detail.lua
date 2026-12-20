local c = require("common")
local api_get = c.api_get
local sanitize_title = c.sanitize_title
local strip_html = c.strip_html
local normalize_status = c.normalize_status
local GENRE_IDS = c.GENRE_IDS
local cover_of = c.cover_of
return function(params)
  local hid = params.id or ""
  if hid == "" then
    return { ok = false, error = "mangafire: missing id" }
  end
  local body, err = api_get("/api/v2/titles/" .. hid, nil)
  if err ~= nil then
    return { ok = false, error = err }
  end
  local d = type(body) == "table" and body.data
  if type(d) ~= "table" then
    return { ok = false, error = "mangafire: no title data for " .. hid }
  end
  local genre_names, authors = {}, {}
  for _, g in ipairs(d.genres or {}) do
    if type(g) == "table" and g.title then
      genre_names[#genre_names + 1] = g.title
    end
  end
  for _, a in ipairs(d.authors or {}) do
    if type(a) == "table" and a.title then
      authors[#authors + 1] = a.title
    end
  end
  return {
    ok = true,
    data = {
      id = d.id or hid,
      name = sanitize_title(d.title),
      cover = cover_of(d.poster),
      status = normalize_status(d.status),
      tags = genre_names,
      release_at = tonumber(d.year) or 0,
      description = strip_html(d.synopsis_html or ""),
      authors = type(authors) == "table" and authors or {},
      artists = {},
      url = "https://mangafire.to" .. tostring(d.url or ("/title/" .. tostring(d.id or hid))),
    },
  }
end
