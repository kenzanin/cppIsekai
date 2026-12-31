-- Scraped from the site's own home page nav.
local GENRES = {
  "Action", "Adult", "Adventure", "Anime", "Comedy", "Cooking", "Drama", "Ecchi",
  "Fantasy", "Gender Bender", "Harem", "Historical", "Horror", "Josei", "Live action",
  "Manga", "Manhua", "Manhwa", "Martial Arts", "Mature", "Mecha", "Mystery",
  "One shot", "Psychological", "Romance", "School Life", "Sci-fi", "Seinen", "Shoujo",
  "Shoujo Ai", "Shounen", "Shounen Ai", "Slice of Life", "Smut", "Soft Yaoi",
  "Soft Yuri", "Sports", "Supernatural", "Tragedy", "Webtoon", "Yaoi", "Yuri",
}
local GENRE_MAP = {}
for _, g in ipairs(GENRES) do
  GENRE_MAP[g] = g:lower():gsub("%s+", "-")
end
return {
  list = GENRES,
  map = GENRE_MAP,
  names = (function()
    local n = {}
    for _, g in ipairs(GENRES) do
      n[#n + 1] = g
    end
    table.sort(n)
    return n
  end)(),
}
