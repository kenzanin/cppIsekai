-- Linkmanga genres: the advanced-search panel on the SERP lists every genre as
-- a checkbox (slug value + printed label). The panel only renders on the SERP,
-- which is Cloudflare-gated, so the browser path serves this one fetch.
local c = require("common")

return function()
  local body = c.fetch_html(c.SITE .. "/?s=&post_type=wp-manga")
  if not body then
    return { ok = false, error = "genres: fetch failed" }
  end
  return { ok = true, data = c.genre_rows(body) }
end
