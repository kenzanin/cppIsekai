-- mkissa detail: persisted GET manga query (plain). The response carries the
-- full title fact sheet: names, authors, description, genres, cover, status,
-- chapter availability. Sub-chapters drive the reader; raw (japanese) ignored.
local c = require("common")

-- status values observed: "Releasing", "Completed", ...; unknown passes through
-- lowercase like the house canonical map, empty -> "unknown".
local function norm_status(s)
  if s == nil or s == "" then
    return "unknown"
  end
  return host.text.normalize_status(tostring(s))
end

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = false, error = "detail: no id" }
  end
  local vars = {
    _id = id,
    search = { allowAdult = false, allowUnknown = false, denyEcchi = false, lite = false, forMe = false, fromSearch = true },
  }
  local data, err = c.gql_get(c.QH_MANGA, vars)
  if not data then
    return { ok = false, error = err }
  end
  local m = data.manga
  if type(m) ~= "table" then
    return { ok = false, error = "detail: no manga for " .. id }
  end

  local cover = ""
  local tb = m.tbObj or {}
  local thumb = tostring(tb.u or m.thumbnail or "")
  if thumb ~= "" then
    cover = c.IMG_CDN .. thumb:gsub("%.webp$", "-md.webp")
  end

  local tags = {}
  for _, g in ipairs(m.genres or {}) do
    tags[#tags + 1] = tostring(g)
  end

  local authors = {}
  for _, a in ipairs(m.authors or {}) do
    authors[#authors + 1] = tostring(a)
  end

  -- airedStart {year, month, date} -> ISO date (month is 1-based here); JSON
  -- numbers arrive as floats, so integral values are formatted to integers.
  local release_at = 0
  local aired = m.airedStart or {}
  if aired.year and aired.month and aired.date then
    release_at = string.format("%d-%02d-%02d", math.floor(aired.year), math.floor(aired.month), math.floor(aired.date))
  end

  local chapters = tonumber((m.availableChapters or {}).sub) or 0

  return {
    ok = true,
    data = {
      id = m._id or id,
      name = tostring(m.name or ""),
      cover = cover,
      status = norm_status(m.status),
      tags = tags,
      release_at = release_at,
      authors = authors,
      description = host.text.clean(tostring(m.description or "")),
      url = "https://mkissa.to/manga/" .. id,
      chapters = chapters,
    },
  }
end
