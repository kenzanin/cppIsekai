-- Odin Scans (odinscans.com): WordPress Madara theme, server-rendered HTML.
-- Same theme as mangasushi/madaradex; genre archives here use the item-default
-- card layout (page-item-detail), not c-tabs-item__content. Envelope
-- { ok, data | error }.
local BASE = "https://www.odinscans.com"
local GENRE_PATH = "/manga-genre/"

local http_req = host.http.fetch_body -- (body, err); nil unless 200.

local function find1(s, pattern)
  return host.re2.capture(pattern, tostring(s or ""))
end

-- Madara dates are d/m/Y ("25/01/2026"), a layout the host parser lacks.
local function date_epoch(s)
  local d, m, y = tostring(s or ""):match("^(%d+)/(%d+)/(%d+)$")
  if not y then
    return 0
  end
  return host.text.date_epoch(string.format("%04d-%02d-%02d", tonumber(y), tonumber(m), tonumber(d))) or 0
end

local function slug_of(href)
  return find1(href, [[/manga/([^/]+)/]]) or find1(href, [[/manga/([^/]+)$]])
end

return {
  BASE = BASE,
  GENRE_PATH = GENRE_PATH,
  http_req = http_req,
  find1 = find1,
  date_epoch = date_epoch,
  slug_of = slug_of,
}
