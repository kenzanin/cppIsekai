-- GodaComic chapters: the detail page prints no chapter list, only data-mid.
-- /chapterlist/<slug> repeats that mid, and /manga/get?mid=<mid>&mode=all then
-- answers the whole list as an HTML fragment (117 rows on a 100-chapter run,
-- where the recent list would stop at 50). Both need the site referer.
-- Chapter ids are "<mid>:<cs>": pages() needs both, and neither alone is
-- unique across series.
local c = require("common")

local function mid_of(slug, detail)
  if detail then
    local mid = host.re2.capture([[data-mid="([^"]+)]], detail)
    if mid then
      return mid
    end
  end
  return host.storage.get("mid:" .. slug) or ""
end

return function(params)
  local slug = params.id or ""
  if slug == "" then
    return { ok = true, data = {} }
  end
  local detail = c.get(c.series_url(slug))
  local mid = mid_of(slug, detail)
  if mid == "" then
    return { ok = false, error = "chapters: no mid for " .. slug }
  end
  host.storage.set("mid:" .. slug, mid)

  local url = c.SITE .. "/manga/get?mid=" .. mid .. "&mode=all"
  local body, err = c.get(url, c.series_url(slug))
  if not body then
    return { ok = false, error = "chapters: " .. err }
  end
  local out, seen = {}, {}
  for _, r in ipairs(c.chapter_rows(body)) do
    local id = mid .. ":" .. r.cs
    if not seen[id] then
      seen[id] = true
      host.storage.set("ch:" .. id, slug .. "|" .. string.format("%g", r.number)) -- pages() fallback key
      out[#out + 1] = {
        id = id,
        number = r.number,
        title = r.title,
        release_at = 0, -- rows print "May 17": no year, so no epoch guess
        pages = 0,
      }
    end
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return { ok = true, data = out }
end
