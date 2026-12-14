-- Linkmanga search: the HTML SERP (/?s=<q>&post_type=wp-manga, page 2+ as
-- /page/<n>/?s=...) prints 10 cards, the result count in its heading and an
-- "Older Posts" pager, so it is the real search. It sits behind Cloudflare, so
-- fetch_html() goes browser-first here. When that fails, the site's own
-- autocomplete feed (admin-ajax, plain curl) still answers a handful of rows
-- with no pager -- better than an empty page.
local c = require("common")
local PER_PAGE = 10

local function serp_url(q, page)
  local qs = "s=" .. host.url_encode(q) .. "&post_type=wp-manga"
  if page > 1 then
    return c.SITE .. "/page/" .. page .. "/?" .. qs
  end
  return c.SITE .. "/?" .. qs
end

-- The pager's last link is /page/<n>/; that is the page count.
local function last_page(html)
  local maxp = 0
  for _, m in ipairs(host.re2.find_all([[/page/(\d+)/\?s=]], html or "") or {}) do
    local n = tonumber(m[2])
    if n and n > maxp then
      maxp = n
    end
  end
  return maxp
end

local function item_of(r)
  return {
    id = r.slug,
    name = r.name,
    cover = r.cover or "",
    status = "unknown",
    tags = {},
    authors = {},
    chapters = 0,
    url = c.series_url(r.slug),
  }
end

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  if q == "" then
    return { ok = true, data = { items = {}, total = 0, pages = 1 } }
  end

  local body = c.fetch_html(serp_url(q, page))
  if body then
    local items = {}
    for _, r in ipairs(c.card_rows(body)) do
      items[#items + 1] = item_of(r)
    end
    if #items > 0 then
      local total = c.total_of(body) or (#items + (page - 1) * PER_PAGE)
      local pages = math.max(last_page(body), page, math.max(1, math.ceil(total / PER_PAGE)))
      return { ok = true, data = { items = items, total = total, pages = pages } }
    end
  end

  local doc, err = c.ajax_search(q)
  if not doc then
    return { ok = false, error = "search: " .. tostring(err) }
  end
  local items = {}
  for _, r in ipairs(c.feed_rows(doc)) do
    items[#items + 1] = item_of(r)
  end
  return { ok = true, data = { items = items, total = #items, pages = 1 } }
end
