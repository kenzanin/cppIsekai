-- Linkmanga pages: the reader page inlines every page as
-- img.wp-manga-chapter-img (43 on a 42-page chapter). The src prints with
-- leading tabs/newlines and lives on linkmanga.com's own uploads host, which
-- answers plain curl with a 200 image/jpeg -- no challenge, no referer.
local c = require("common")

return function(params)
  local href = params.id or params.chapter or ""
  if href == "" then
    return { ok = true, data = {} }
  end
  local url = host.url_abs(c.SITE, href)
  local body = c.fetch_html(url)
  if not body then
    return { ok = false, error = "pages: fetch failed for " .. url }
  end
  local pages = c.page_urls(body)
  if #pages == 0 then
    return { ok = false, error = "pages: no images for " .. url }
  end
  return { ok = true, data = pages }
end
