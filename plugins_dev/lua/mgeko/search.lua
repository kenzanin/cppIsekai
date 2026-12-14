-- Mgeko search: /browse-comics/data/?q=<query>&include_genres=<csv>&page=<n>
-- answers one JSON object whose results_html holds 24 comic cards, plus
-- total_results / num_pages. An empty query with no genres browses everything.
-- safe_mode=0 matches the site's own filter state (the "Hide NSFW" toggle the
-- captured session had off); leaving it out silently drops series from results.
local c = require("common")

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local tags = params.tags or ""
  local qs = "page=" .. page .. "&safe_mode=0"
  if q ~= "" then
    qs = qs .. "&q=" .. host.url_encode(q)
  end
  if tags ~= "" then
    qs = qs .. "&include_genres=" .. host.url_encode(tags)
  end
  local doc, err = c.get_json(c.SITE .. "/browse-comics/data/?" .. qs)
  if not doc then
    return { ok = false, error = "search: " .. err }
  end
  local items = {}
  for _, r in ipairs(c.card_rows(doc.results_html)) do
    items[#items + 1] = {
      id = r.slug,
      name = r.name,
      cover = r.cover,
      status = "unknown",
      tags = {},
      authors = {},
      chapters = 0,
      url = c.series_url(r.slug),
    }
  end
  return { ok = true, data = {
    items = items,
    total = tonumber(doc.total_results) or #items,
    pages = math.max(1, tonumber(doc.num_pages) or 1),
  } }
end
