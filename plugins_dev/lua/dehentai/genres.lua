-- DeHentai genres: /books/tags -> [{title,tag},...]; the UI renders string chips.
local c = require("common")

return function()
  local doc, err = c.get_json("/books/tags")
  if not doc then
    return { ok = false, error = "genres: " .. err }
  end
  local names = {}
  for _, t in ipairs(doc) do
    if t.title then
      names[#names + 1] = t.title
    end
  end
  table.sort(names)
  return { ok = true, data = names }
end
