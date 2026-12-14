-- Linkmanga chapters: the detail page prints the whole list (256 rows on a
-- 255-chapter run, no "load more" ajax), so one fetch serves it. The printed
-- label is the number source and the row date is "%B %d, %Y".
local c = require("common")

return function(params)
  local slug = params.id or ""
  if slug == "" then
    return { ok = true, data = {} }
  end
  local body = c.fetch_html(c.series_url(slug))
  if not body then
    return { ok = false, error = "chapters: fetch failed for " .. tostring(slug) }
  end
  local out, seen = {}, {}
  for _, r in ipairs(c.chapter_rows(body)) do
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
