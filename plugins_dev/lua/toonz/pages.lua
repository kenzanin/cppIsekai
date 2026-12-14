-- Toonz reader DOM is Cloudflare-gated: every wreq profile and plain curl get
-- "Just a moment..." on /manga/<slug>/chapter/<n>. The app-local browser walks
-- the real page and returns its HTML; the RSC payload in that HTML carries
-- the complete /uploads/chapters/ image list even when the DOM renders one page.
local c = require("common")

-- Evaluated in the page; lightpanda/Chrome returns the whole HTML. The reader
-- renders only the current page (paged mode) or the first pages (vertical mode),
-- but the Next.js RSC payload in that HTML carries every image filename.
local HARVEST = "document.documentElement.outerHTML"

return function(params)
  local comic, slug, chslug = c.parse_chapter_id(params.id or params.ch_id or params.chapter)
  if not comic then
    return { ok = false, error = slug }
  end
  local url = c.SITE .. "/manga/" .. slug .. "/chapter/" .. chslug
  local _, gerr = host.browser.call("goto", { url = url, timeout_ms = 60000 })
  if gerr ~= nil then
    return { ok = false, error = "pages: goto failed: " .. tostring(gerr) }
  end
  local _, werr = host.browser.call("wait", {
    expression = "document.documentElement.outerHTML.indexOf('chapters/') >= 0",
    timeout_ms = 10000,
  })
  if werr ~= nil then
    return { ok = false, error = "pages: wait failed: " .. tostring(werr) }
  end
  local out, eerr = host.browser.call("evaluate", { script = HARVEST, timeout_ms = 60000 })
  if eerr ~= nil then
    return { ok = false, error = "pages: evaluate failed: " .. tostring(eerr) }
  end
  local paths = c.page_paths(tostring(out or ""))
  local pages = {}
  for _, p in ipairs(paths) do
    pages[#pages + 1] = host.url_abs(c.SITE, "/uploads/" .. p)
  end
  if #pages == 0 then
    return { ok = false, error = "pages: no images for " .. url }
  end
  return { ok = true, data = pages }
end
