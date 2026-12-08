-- Verbatim credit/release blocks from plugins_dev/lua/atsumaru/detail.lua,
-- isolated from its HTTP fetch (HAR 2026-12-08: authors[] tags each credit
-- Author|Artist, released is epoch ms). Kept in sync by hand.
local function epoch_ms(v)
  return math.floor((tonumber(v) or 0) / 1000)
end

local function credits(list)
  local authors, artists = {}, {}
  for _, a in ipairs(type(list) == "table" and list or {}) do
    if type(a) == "table" and a.name then
      local credit = (tostring(a.type or "author"):lower() == "artist") and artists or authors
      credit[#credit + 1] = a.name
    end
  end
  return authors, artists
end

function handle(req)
  local authors, artists = credits(req.params.authors)
  return {
    ok = true,
    data = { authors = authors, artists = artists, release_at = epoch_ms(req.params.released) },
  }
end
