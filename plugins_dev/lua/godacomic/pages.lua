-- GodaComic pages: /chapter/getcontent?m=<mid>&c=<cs> answers a fragment whose
-- img data-srcs are the page list in order (the <noscript> twin repeats each
-- one, and the first img is the site's promo banner). The fragment answers 403
-- without a referer, so the reader URL is sent as one.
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
  return { ok = true, data = pages }
end
