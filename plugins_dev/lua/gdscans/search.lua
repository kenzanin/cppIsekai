local c = require("common")
local BASE = c.BASE
local trim = c.trim
local unescape = c.unescape
local strip_html = c.strip_html
local http_req = c.http_req
local find_all = c.find_all
local find1 = c.find1
return function(params)
  local q = params.title or params.query or params.q or ""
  local page = math.max(1, tonumber(params.page) or 1)
  local genres = params.tags or params.genres or {}
  if type(genres) == "string" then
    local list = {}
    for name in genres:gmatch("[^,]+") do
      list[#list + 1] = trim(name)
    end
    genres = list
  end

  -- Genre archives: /manga-genre/<slug>/ with /page/N/ pagination.
  if type(genres) == "table" and #genres > 0 then
    local slug = genres[1]:lower():gsub("%s+", "-")
    local url = BASE .. "/manga-genre/" .. host.url_encode(slug) .. "/"
    if page > 1 then
      url = url .. "page/" .. tostring(page) .. "/"
    end
    local body, err = http_req(url)
    if err ~= nil then
      return { ok = false, error = err }
    end
    local items, seen = {}, {}
    for _, m in ipairs(find_all(body, [[(?s)<div[^>]*class="[^"]*page-item-detail[^"]*".*?post-title.*?</h3>]])) do
      local card = m[1]
      local href = find1(card, [[href="([^"]*/manga/[^"/]+/)"]])
      if href then
        local slug = find1(href, [[/manga/([^/]+)/]]) or find1(href, [[/manga/([^/]+)$]])
        if slug and not seen[slug] then
          seen[slug] = true
          local cover = find1(card, [[data-src="[\t\n\s]*(https?://[^"]+)"]]) or find1(card, [[\ssrc="(https?://[^"]+)"]])
          local title = find1(card, [[<h[1-6][^>]*>\s*<a[^>]*>([^<]+)</a>]])
          items[#items + 1] = { id = slug, name = unescape(trim(title or "")), cover = trim(cover or "") }
        end
      end
    end
    return { ok = true, data = { items = items, total = #items } }
  end

  -- Search via admin-ajax (JSON). Madara GET search is unreliable; use the
  -- site's own ajax endpoint that answers {success, data:[{title,url,type}]}.
  local body, err = http_req(BASE .. "/wp-admin/admin-ajax.php", {
    method = "POST",
    body = "action=wp-manga-search-manga&title=" .. host.url_encode(q),
    headers = { ["X-Requested-With"] = "XMLHttpRequest", ["Content-Type"] = "application/x-www-form-urlencoded" },
  })
  if err ~= nil then
    return { ok = false, error = err }
  end
  local ok, doc = pcall(json.decode, body or "")
  if not ok or type(doc) ~= "table" then
    return { ok = false, error = "gdscans: bad search json" }
  end
  if doc.success ~= true or type(doc.data) ~= "table" then
    return { ok = true, data = { items = {}, total = 0 } }
  end
  local items, seen = {}, {}
  for _, row in ipairs(doc.data) do
    if type(row) == "table" and row.url then
      local slug = find1(row.url, [[/manga/([^/]+)/?$]]) or find1(row.url, [[/manga/([^/]+)$]])
      if slug and not seen[slug] then
        seen[slug] = true
        items[#items + 1] = { id = slug, name = unescape(trim(row.title or "")), cover = "" }
      end
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end
