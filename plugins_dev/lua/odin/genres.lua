-- Only the genre archives the site actually serves (verified live 2026-12-07):
-- the rest of Madara's stock list 404s here.
local GENRES = {
  { name = "Romance", slug = "romance" },
  { name = "Shoujo", slug = "shoujo" },
  { name = "Shounen", slug = "shounen" },
  { name = "Webtoon", slug = "webtoon" },
}
local GENRE_MAP = {}
for _, g in ipairs(GENRES) do
  GENRE_MAP[g.name] = g.slug
end
return {
  list = GENRES,
  map = GENRE_MAP,
  names = (function()
    local n = {}
    for _, g in ipairs(GENRES) do
      n[#n + 1] = g.name
    end
    return n
  end)(),
}
