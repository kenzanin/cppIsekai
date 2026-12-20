local c = require("common")
local api_get = c.api_get
local sanitize_title = c.sanitize_title
local strip_html = c.strip_html
local normalize_status = c.normalize_status
local GENRE_IDS = c.GENRE_IDS
local cover_of = c.cover_of
return function(params)
  local hid = params.id or ""
  if hid == "" then
    return { ok = true, data = {} }
  end
  local out, page = {}, 1
  -- up to 3 pages (200/page), newest-first upstream; sort ascending like mangadex
  -- (host routes pages/CBZ by chapter number and expects reading order)
  while page <= 3 do
    local body, err = api_get("/api/v2/titles/" .. hid .. "/chapters", {
      language = "en",
      limit = "200",
      order = "desc",
      page = tostring(page),
      sort = "number",
    })
    if err ~= nil then
      return { ok = false, error = err }
    end
    local items = type(body.data) == "table" and (body.data.items or body.data) or body.items or {}
    if #items == 0 then
      break
    end
    for _, c in ipairs(items) do
      if type(c) == "table" and c.id then
        -- upstream sends number=0 for entries that only carry a numeric name
        -- (e.g. title "48"); fall back to the leading number in the name.
        -- ponytail: a genuine prequel ch 0 whose name starts with a number
        -- (other than 0) would be renumbered; none seen on mangafire yet.
        local num = tonumber(c.number)
        if not num or num == 0 then
          local from_name = tonumber(tostring(c.name or ""):match("^%s*(%d+%.?%d*)"))
          if from_name and from_name ~= 0 then
            num = from_name
          end
        end
        num = num or 0
        local cid = tonumber(c.id)
        out[#out + 1] = {
          id = cid and string.format("%.0f", cid) or tostring(c.id),
          number = num,
          title = c.name or "",
          release_at = tonumber(c.createdAt or c.created_at) or 0,
          pages = tonumber(c.pages) or tonumber(c.pageCount) or 0,
        }
      end
    end
    local meta = body.meta or (type(body.data) == "table" and body.data.meta) or {}
    local has_next = meta.has_more or meta.hasNext or meta.has_next
    local last_page = tonumber(meta.last_page or meta.lastPage) or (has_next and math.huge or 1)
    if not has_next or page >= last_page then
      break
    end
    page = page + 1
  end
  table.sort(out, function(a, b)
    return (a.number or 0) < (b.number or 0)
  end)
  return { ok = true, data = out }
end
