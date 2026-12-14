-- Verbatim pure helpers from plugins_dev/lua/dehentai/common.lua, isolated from
-- the HTTP fetch. The API returns cover paths on a separate media host; the
-- plugin must prefix them exactly once and split the pipe-separated tag field.
local function cover_of(book)
  if not book or not book.cover or book.cover == "" then
    return ""
  end
  local cover = book.cover
  if cover:match("^https?://") then
    return cover
  end
  return (book.host or "https://media.dehentai.com") .. cover
end

local function split_tags(s)
  local out = {}
  for t in tostring(s or ""):gmatch("[^|]+") do
    if t ~= "" then
      out[#out + 1] = t
    end
  end
  return out
end

function handle(req)
  if req.method == "cover_of" then
    return { ok = true, data = { cover = cover_of(req.params.book) } }
  end
  if req.method == "split_tags" then
    return { ok = true, data = { tags = split_tags(req.params.tags) } }
  end
  return { ok = false, error = "unknown method" }
end
