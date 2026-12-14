-- Toonz genres: /api/genres -> [{name,slug},...]; the UI renders string chips.
local c = require("common")

return function()
  local doc, err = c.get_json("/api/genres")
  if not doc then
    return { ok = false, error = "genres: " .. err }
  end
  local names = c.genre_names(doc)
  table.sort(names)
  return { ok = true, data = names }
end
