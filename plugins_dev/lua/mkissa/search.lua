-- mkissa search: persisted GET query, plain JSON. Sorts by the site's Top
-- ranking; page maps onto the 26-row site pager (limit only scales the fetch).
local c = require("common")

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local limit = tonumber(params.limit) or c.PAGE_SIZE
  if q == "" then
    return { ok = true, data = { items = {}, total = 0 } }
  end
  local vars = {
    search = {
      sortBy = "Top",
      isManga = true,
      query = q,
      listProfile = "browse",
      allowAdult = false,
      allowUnknown = false,
      denyEcchi = false,
      lite = false,
    },
    limit = limit,
    page = page,
  }
  local data, err = c.gql_get(c.QH_SEARCH, vars)
  if not data then
    return { ok = false, error = err }
  end
  local mangas = data.mangas or {}
  local items = {}
  for _, m in ipairs(mangas.edges or {}) do
    local cover = ""
    local tb = m.tbObj or {}
    local thumb = tostring(tb.u or m.thumbnail or "")
    if thumb ~= "" then
      -- 90px -sm variant is tiny; md (300px) is the DGUI grid sweet spot.
      cover = c.IMG_CDN .. thumb:gsub("%.webp$", "-md.webp")
    end
    local chapters = tonumber((m.availableChapters or {}).sub) or 0
    items[#items + 1] = {
      id = m._id,
      name = tostring(m.name or ""),
      cover = cover,
      status = "unknown", -- search edges carry no status field
      tags = {},
      release_at = 0,
      chapters = chapters,
    }
  end
  return { ok = true, data = { items = items, total = tonumber((mangas.pageInfo or {}).total) or #items } }
end
