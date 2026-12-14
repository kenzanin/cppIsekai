-- GodaComic search: /s/<q>?page=N for a title, /manga-tag/<slug>/page/N for a
-- tag. Both list 18-30 cards plus a real pager; the search heading prints
-- "Total:<n>" so the pager can divide by the page size. An empty query with no
-- tag browses /allmanga/.
local c = require("common")

local SEARCH_PER_PAGE = 30
local BROWSE_PER_PAGE = 18

local function tag_url(name)
  local slug = c.tag_slugs[name]
  if not slug then
    slug = name:lower():gsub("[^%w]+", "-"):gsub("^%-+", ""):gsub("%-+$", "")
  end
  return slug
end

local function total_of(html)
  local raw = host.re2.capture([[Total:<span class="text-red-700">(\d+)</span>]], html or "")
  return tonumber(raw)
end

-- The pager prints the last page as a link (/manga-tag/isekai/page/61); the
-- count is the largest page number in the block, not the number of buttons.
local function last_page(html)
  local maxp = 0
  for _, m in ipairs(host.re2.find_all([[/page/(\d+)]], html or "") or {}) do
    local n = tonumber(m[2])
    if n and n > maxp then
      maxp = n
    end
  end
  return maxp
end

return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local tags = params.tags or params.genres or ""
  if type(tags) == "table" then
    tags = tags[1] or ""
  end

  local url, per_page
  if tags ~= "" then
    url = c.SITE .. "/manga-tag/" .. tag_url(tags) .. "/page/" .. page
    per_page = BROWSE_PER_PAGE
  elseif q ~= "" then
    url = c.SITE .. "/s/" .. host.url_encode(q)
    if page > 1 then
      url = url .. "?page=" .. page
    end
    per_page = SEARCH_PER_PAGE
  else
    url = c.SITE .. "/allmanga/page/" .. page
    per_page = BROWSE_PER_PAGE
  end

  local body, err = c.get(url)
  if not body then
    return { ok = false, error = "search: " .. err }
  end
  local items = {}
  for _, r in ipairs(c.card_rows(body)) do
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
  local total = total_of(body)
  local pages = last_page(body)
  if pages == 0 then
    pages = total and math.max(1, math.ceil(total / per_page)) or (page > 1 and page or 1)
  end
  -- Only the search heading prints a count; the browse/tag lists do not, so
  -- their total is the pager's page count times the page size.
  return { ok = true, data = {
    items = items,
    total = total or pages * per_page,
    pages = pages,
  } }
end
