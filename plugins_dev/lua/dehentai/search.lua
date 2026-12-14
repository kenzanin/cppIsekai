-- DeHentai search: title query -> /books?field=title&query=..., or tags chip
-- -> /books?tags=... . The API returns 72 books/page plus a page count.
local c = require("common")

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local path
  local tags = params.tags or ""
  if tags ~= "" then
    path = "/books?tags=" .. c.url_encode(tags) .. "&page=" .. page
  else
    if q == "" then
      return { ok = false, error = "search: query required" }
    end
    path = "/books?field=title&query=" .. c.url_encode(q) .. "&page=" .. page
  end
  local doc, err = c.get_json(path)
  if not doc then
    return { ok = false, error = "search: " .. err }
  end
  local items = {}
  for _, b in ipairs(doc.books or {}) do
    if b.gid then
      items[#items + 1] = {
        id = b.gid,
        name = b.title or "",
        cover = c.cover_of(b),
        status = "unknown",
        tags = c.split_tags(b.tags),
        release_at = host.text.date_epoch(tostring(b.dt or "")) or 0,
        chapters = 1,
      }
    end
  end
  return { ok = true, data = { items = items, total = (tonumber(doc.pages) or 0) * 72, pages = tonumber(doc.pages) or 0 } }
end
