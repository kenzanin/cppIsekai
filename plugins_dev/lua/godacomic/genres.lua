-- GodaComic genres: /allmanga/ lists every tag as a chip button next to its
-- href slug; that href is the only reliable slug map ("Martial Arts" is
-- /manga-tag/martial-arts, and a stale /manga-tag/martialarts also exists).
local c = require("common")

return function()
  local body, err = c.get(c.SITE .. "/allmanga/")
  if not body then
    return { ok = false, error = "genres: " .. err }
  end
  return { ok = true, data = c.genre_rows(body) }
end
