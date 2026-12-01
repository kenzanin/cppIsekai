local c = require("common")
local BASE = c.BASE
local OPTS = c.OPTS
local http_req = c.http_req
local find1 = c.find1
local clean = c.clean
local first = c.first
local get_json = c.get_json
local json_url = c.json_url
local split_id = c.split_id
local tags_of = c.tags_of
return function(params)
  local q = clean(params.title or params.query or params.q or "")
  local page = math.max(1, tonumber(params.page) or 1)
  -- Upstream search only honors the q param; title= returns a generic first
  -- page (zero matches for many queries).
  local path = "/search?q="
    .. host.url_encode(q)
    .. "&sort=best&classes%5B%5D=Series&classes%5B%5D=Chapter&classes%5B%5D=Doujin"
  if page > 1 then
    path = path .. "&page=" .. page
  end
  local body, err = http_req(path)
  if not body or body == "" then
    return { ok = false, error = err }
  end
  local hrefs = host.html.attr(body, ".chapter-list a.name[href]", "href") or {}
  local names = host.html.select(body, ".chapter-list a.name[href]") or {}
  local items, seen = {}, {}
  for i, href in ipairs(hrefs) do
    local dir, permalink = href:match("^/(%w+)/([^/?#]+)")
    if dir and permalink and not seen[href] then
      seen[href] = true
      items[#items + 1] = {
        id = dir .. ":" .. permalink,
        name = clean(names[i] or permalink:gsub("_", " ")),
        cover = "",
        url = BASE .. href,
      }
    end
  end
  -- cover lives only in the per-series JSON; chapter rows borrow their series cover.
  -- ponytail: cap at 12 series lookups so a broad query cannot fan out into 40 slow fetches.
  -- The search listing has no cover. A series cover comes from its HTML page
  -- (the JSON endpoint resets intermittently); a chapter row borrows the cover
  -- of the series it links to, when that series is already on this page.
  local covers = {}
  local function cover_for(permalink)
    local key = "/series/" .. permalink
    if covers[key] then return covers[key] end
    local page = http_req(key)
    local raw = page and page:match('src="([^"]*/system/tag_contents_covers/[^"]+)"')
    if raw and raw ~= "" then
      local url = host.url_abs(BASE, host.text.unescape(raw))
      covers[key] = url
      return url
    end
    return nil
  end
  local slugs = {}
  for _, it in ipairs(items) do
    local dir, permalink = split_id(it.id)
    if dir == "series" then
      slugs[permalink] = true
    end
  end
  for _, it in ipairs(items) do
    local dir, permalink = split_id(it.id)
    local series = (dir == "series" and permalink) or nil
    if dir == "chapters" then
      local slug = permalink:gsub("%W*_[Cc]h%W+$", "")
      series = slugs[slug] and slug or nil
    end
    it.cover = (series and cover_for(series)) or ""
  end
  local has_next = #host.html.attr(body, ".pagination a[rel=next]", "href") > 0
  return { ok = true, data = { items = items, pages = page + (has_next and 1 or 0) } }
end
