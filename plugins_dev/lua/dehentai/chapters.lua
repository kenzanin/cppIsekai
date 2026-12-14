-- DeHentai chapters: a book is a single-chapter doujin. One synthetic chapter
-- keyed by the book gid; its page count comes from the detail response.
local c = require("common")

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = true, data = {} }
  end
  local b, err = c.get_json("/books/" .. c.url_encode(id))
  if not b then
    return { ok = false, error = "chapters: " .. err }
  end
  return {
    ok = true,
    data = {
      {
        id = b.gid or id,
        number = 1,
        title = b.title or "Chapter",
        release_at = host.text.date_epoch(tostring(b.dt or "")) or 0,
        pages = tonumber(b.pages) or 0,
      },
    },
  }
end
