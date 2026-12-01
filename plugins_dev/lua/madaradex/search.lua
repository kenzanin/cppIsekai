local c = require("common")
local BASE = c.BASE
local INDEX = c.INDEX
local http_req = c.http_req
local find1 = c.find1
local abs_url = c.abs_url
local genre_ids = c.genre_ids

-- UI genre names -> index filter fragment (genre_state[<id>]=include). The
-- ids live in the index page's filter form, so one extra fetch when filtering.
local function genre_filter(tags)
  if type(tags) ~= "table" or #tags == 0 then
    return ""
  end
  local body, err = http_req(INDEX .. "?mdxr_index=1")
  if err ~= nil then
    return ""
  end
  local ids, parts = genre_ids(body), {}
  for _, name in ipairs(tags) do
    local id = ids[name]
    if id then
      parts[#parts + 1] = "genre_state[" .. id .. "]=include"
    end
  end
  if #parts == 0 then
    return ""
  end
  return "&" .. table.concat(parts, "&") .. "&match=all"
end

-- The reader theme answers search on its index page (/all/?mdxr_index=1&q=);
-- admin-ajax mdx_search returns an empty body, and the old theme's card
-- classes are gone. Cards are <article class="mdxr-card"> blocks.
return function(params)
  local q = host.text.trim(tostring(params.title or params.query or params.q or ""))
  local page = math.max(1, tonumber(params.page) or 1)
  local tags = params.tags or params.genres or {}
  if type(tags) == "string" then
    local list = {}
    for name in tags:gmatch("[^,]+") do
      list[#list + 1] = name:match("^%s*(.-)%s*$")
    end
    tags = list
  end

  local url = page > 1 and (BASE .. "/all/page/" .. page .. "/?mdxr_index=1") or (INDEX .. "?mdxr_index=1")
  if q ~= "" then
    url = url .. "&q=" .. host.url_encode(q)
  end
  url = url .. genre_filter(tags)

  local body, err = http_req(url)
  if err ~= nil then
    return { ok = false, error = err }
  end

  local items, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[(?s)<article class="mdxr-card.*?</article>]], body)) do
    local card = m[1]
    local slug = find1(card, [[href="[^"]*/title/([^"/]+)/"]])
    if slug and slug ~= "" and not seen[slug] then
      seen[slug] = true
      local name = find1(card, [[<h[1-6]><a[^>]*title="([^"]+)]])
        or host.text.strip_html(find1(card, [[(?s)<h[1-6]><a[^>]*>(.*?)</a>]]) or "")
      local cover = find1(card, [[<img[^>]+src="([^"]+)]]) or ""
      items[#items + 1] = {
        id = slug,
        name = host.text.unescape(host.text.trim(name)),
        cover = cover ~= "" and abs_url(cover) or "",
      }
    end
  end
  return { ok = true, data = { items = items, total = #items } }
end
