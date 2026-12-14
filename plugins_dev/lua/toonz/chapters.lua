-- Toonz chapters: /api/comics/<id>/chapters is ordered newest-first and carries
-- pageCount + ISO date. Composite ids keep the series and chapter slugs so the
-- gated reader URL can be reconstructed without another lookup.
local c = require("common")

return function(params)
  local id = c.id_str(params.id)
  if id == "" then
    return { ok = true, data = {} }
  end
  local doc, err = c.get_json("/api/comics/" .. c.url_encode(id) .. "/chapters")
  if not doc then
    return { ok = false, error = "chapters: " .. err }
  end
  local slug = c.series_slug(id)
  local rows = {}
  for _, ch in ipairs(doc.chapters or {}) do
    local num = tonumber(ch.chapterNumber) or 0
    -- The reader route is /chapter/<number> (e.g. 43), while the API's slug is
    -- chapter-43 -- using the slug in the URL lands on a 404 with no images.
    local numstr = tostring(ch.chapterNumber or ""):gsub("%.0+$", "")
    if numstr == "" then
      numstr = string.format("%.0f", num)
    end
    rows[#rows + 1] = {
      id = c.chapter_id(id, slug, numstr),
      number = num,
      title = ch.title or "",
      release_at = host.text.date_epoch(tostring(ch.date or "")) or 0,
      pages = tonumber(ch.pageCount) or 0,
    }
  end
  table.sort(rows, function(a, b) return a.number > b.number end)
  return { ok = true, data = rows }
end
