-- GodaComic pages: /chapter/getcontent?m=<mid>&c=<cs> answers a fragment whose
-- img data-srcs are the page list in order (the <noscript> twin repeats each
-- one, and the first img is the site's promo banner). The fragment answers 403
-- without a referer, so the reader URL is sent as one.
--
-- Mirrors die one release at a time (a dead chapt.top host answers CF 504 to
-- everything), so one probe decides: alive -> the mirror urls stand; dead ->
-- the same release from comick.art, each url carrying `#ref=` for its CDN.
local c = require("common")

return function(params)
  local id = params.id or params.chapter or ""
  if id == "" then
    return { ok = true, data = {} }
  end
  local mid, cs = tostring(id):match("^(%d+):(%d+)$")
  if not mid then
    return { ok = false, error = "pages: bad chapter id " .. tostring(id) }
  end
  local url = c.SITE .. "/chapter/getcontent?m=" .. mid .. "&c=" .. cs
  local body, err = c.get(url, c.SITE .. "/")
  if not body then
    return { ok = false, error = "pages: " .. err }
  end
  local pages = c.page_urls(body)
  if #pages == 0 then
    return { ok = false, error = "pages: no images for " .. url }
  end
  local alive = c.alive(pages[1])
  local slug, number = (host.storage.get("ch:" .. id) or ""):match("^(.-)|([%d.]+)$")
  local alt = (not alive and slug) and c.comick_pages(slug, tonumber(number)) or nil
  -- No working source yields NO urls: a dead mirror persisted in chapter_pages
  -- is served verbatim and tarpits every /cache/img; empty renders 'No pages.'
  return { ok = true, data = c.fallback_pages(pages, alive, alt) }
end
