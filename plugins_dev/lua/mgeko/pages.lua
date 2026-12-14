-- Mgeko pages: the reader page inlines every page image as img.mgr-page (38
-- tags on a 37-page chapter, the last being the site's credits strip), so a
-- plain fetch is enough -- no browser, unlike the Cloudflare-gated sites.
local c = require("common")

return function(params)
  local href = params.id or params.chapter or ""
  if href == "" then
    return { ok = true, data = {} }
  end
  local url = host.url_abs(c.SITE, href)
  local body, err = c.get(url)
  if not body then
    return { ok = false, error = "pages: " .. err }
  end
  local pages = c.page_urls(body)
  if #pages == 0 then
    return { ok = false, error = "pages: no images for " .. url }
  end
  return { ok = true, data = pages }
end
