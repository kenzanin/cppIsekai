local c = require("common")
local sanitize_title = c.sanitize_title
local strip_html = c.strip_html
local normalize_status = c.normalize_status
local GENRE_IDS = c.GENRE_IDS
local cover_of = c.cover_of
return function()
  local names = require("genres").names
  return { ok = true, data = names }
end
