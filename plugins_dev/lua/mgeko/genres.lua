-- Mgeko genres: the browse page's advanced filter panel lists every genre as a
-- chip button (data-group="include_genres" data-value="..."), so one fetch of
-- /browse-comics/ is the taxonomy -- there is no genre API.
local c = require("common")

return function()
  local body, err = c.get(c.SITE .. "/browse-comics/")
  if not body then
    return { ok = false, error = "genres: " .. err }
  end
  return { ok = true, data = c.genre_names(body) }
end
