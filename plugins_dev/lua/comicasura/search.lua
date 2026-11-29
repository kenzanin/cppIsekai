-- comicasura search: GET /advanced-search?name=<q>&page=<n>. Slugs come from
-- the result anchors; covers/titles from the same-row <img alt + thumb src>
-- pairs, keyed by thumb basename so coverless entries never shift the rest.
local c = require("common")
local BASE = c.BASE
local http_req = c.http_req
local find_all = c.find_all
local titlecase = c.titlecase
local basename_slug = c.basename_slug

return function(params)
  local q = tostring(params.title or params.query or params.q or ""):gsub("^%s+", ""):gsub("%s+$", "")
  if q == "" then
    return { ok = false, error = "comicasura: empty query" }
  end
  local page = math.max(1, tonumber(params.page) or 1)
  local body, err = http_req(BASE .. "/advanced-search?name=" .. host.url_encode(q) .. "&page=" .. page)
  if not body then
    return { ok = false, error = err or "comicasura: search failed" }
  end

  local slugs, seen = {}, {}
  for _, m in ipairs(find_all(body, [[<a href="https://comicasura%.net/manga/([a-z0-9%-]+)">]]) or {}) do
    local slug = m[2]
    if slug ~= "" and not seen[slug] then
      seen[slug] = true
      slugs[#slugs + 1] = slug
    end
  end

  local covers, titles = {}, {}
  for _, p in ipairs(find_all(body, [[<img alt="([^"]*)"[^>]*src="(https?://[^"]+/thumb/[^"]+)"]]) or {}) do
    local key = basename_slug(p[3])
    if key ~= "" then
      covers[key] = p[3]
      titles[key] = host.text.trim(p[2])
    end
  end

  local items = {}
  for _, slug in ipairs(slugs) do
    items[#items + 1] = {
      id = slug,
      name = titles[slug] ~= "" and titles[slug] or titlecase(slug),
      cover = covers[slug] or "",
    }
  end
  -- the archive paginates server-side (?page=N) but renders no total; the
  -- last page simply comes back empty, so count pages the same cheap way the
  -- house ports do: walk while the previous fetch had a full roster.
  local per_page = #items -- full pages carry the same roster size
  local pages, last = 1, #items
  if per_page > 0 then
    while pages < 64 do
      local nb = http_req(BASE .. "/advanced-search?name=" .. host.url_encode(q) .. "&page=" .. (pages + 1))
      local n = 0
      if nb then
        local seen2 = {}
        n = 0
        for _, m in ipairs(find_all(nb, [[<a href="https://comicasura%.net/manga/([a-z0-9%-]+)">]]) or {}) do
          if m[2] ~= "" and not seen2[m[2]] then
            seen2[m[2]] = true
            n = n + 1
          end
        end
      end
      if n == 0 then
        break
      end
      pages = pages + 1
      last = n
      if n < per_page then
        break
      end
    end
  end
  return { ok = true, data = { items = items, total = (pages - 1) * per_page + last, pages = pages } }
end
