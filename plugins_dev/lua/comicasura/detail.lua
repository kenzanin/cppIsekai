-- comicasura detail: everything from the /manga/<slug> page (h1, og:image,
-- Status row, Author row, grey synopsis <p>, manga-list genre anchors).
local c = require("common")
local BASE = c.BASE
local http_req = c.http_req
local find1 = c.find1
local find_all = c.find_all

return function(params)
  local slug = host.text.trim(tostring(params.id or ""))
  if slug == "" then
    return { ok = false, error = "comicasura: missing id" }
  end
  local body, err = http_req(BASE .. "/manga/" .. slug)
  if not body then
    return { ok = false, error = err or "comicasura: detail failed" }
  end

  local genres, seen = {}, {}
  for _, m in ipairs(find_all(body, [[/manga%-list/([a-z0-9_%-]+)"[^>]*>%s*([A-Za-z0-9 ][^<]-)%s*</a>]]) or {}) do
    local g = host.text.trim(m[3])
    if g ~= "" and not seen[g] then
      seen[g] = true
      genres[#genres + 1] = g
    end
  end

  local desc = find1(body, [[<p class="text%-%[#A2A2A2%] mb%-3">(%-%-)]] and [[<p class="text%-%[#A2A2A2%] mb%-3">([\s\S]-)</p>]] or "") or ""
