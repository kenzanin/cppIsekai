-- xcomic chapters: the full list lives on /source/<srcId> (one source per
-- scanlation group; SSR renders 198 chapters, older pages via &page=N, each
-- 120 rows). The /title/<tid> page's state carries the first source id as
-- "/source/<srcId>". Chapter id = the /chapter/<cid> route id.
local c = require("common")

local function source_id(title_html)
  return title_html:match('href="/source/([a-z0-9]+)"')
end

local function fetch_source(src)
  local out = {}
  for page = 1, 100 do
    local url = c.SITE .. "/source/" .. src
    if page > 1 then
      url = url .. "?page=" .. page
    end
    local h = c.body(url)
    if not h then
      break
    end
    local n = 0
    for cid, label in h:gmatch('href="/chapter/([a-z0-9]+)"[^>]*>([^<]+)</a>') do
      -- label is "Volume 1 Chapter 6": take the chapter number, not the volume
      local num = label:match("[Cc]hapter%s*([%d.]+)") or label:match("([%d.]+)%s*$")
      if num then
        out[#out + 1] = { cid = cid, num = tonumber(num) }
        n = n + 1
      end
    end
    if n == 0 then
      break
    end
  end
  return out
end

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = true, data = {} }
  end
  local h, err = c.body(c.SITE .. "/title/" .. id)
  if not h then
    return { ok = false, error = "chapters: " .. err }
  end
  local src = source_id(h)
  if not src then
    return { ok = false, error = "chapters: no source link on title page" }
  end

  local list = fetch_source(src)
  -- dedupe by cid, keep max page coverage, sort by number asc
  local seen, items = {}, {}
  for _, e in ipairs(list) do
    if not seen[e.cid] then
      seen[e.cid] = true
      items[#items + 1] = {
        id = e.cid,
        number = e.num,
        title = "Chapter " .. e.num,
        release_at = 0,
        pages = 0,
      }
    end
  end
  table.sort(items, function(a, b)
    return a.number < b.number
  end)
  return { ok = true, data = items }
end
