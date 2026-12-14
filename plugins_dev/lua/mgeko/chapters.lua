-- Mgeko chapters: /manga/<slug>/ prints only the newest ~50 rows, so when the
-- page links its all-chapters view the full list is fetched from there. Ids are
-- the reader href as printed (root-relative), which pages() resolves.
local c = require("common")

return function(params)
  local slug = params.id or ""
  if slug == "" then
    return { ok = true, data = {} }
  end
  local body, err = c.get(c.series_url(slug))
  if not body then
    return { ok = false, error = "chapters: " .. err }
  end
  local source = c.chapter_source(body, slug)
  local out, seen = {}, {}
  for _, r in ipairs(c.chapter_rows(source)) do
    if not seen[r.href] then
      seen[r.href] = true
      out[#out + 1] = {
        id = r.href,
        number = r.number,
        title = r.title,
        release_at = r.release_at,
        pages = 0,
      }
    end
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return { ok = true, data = out }
end
