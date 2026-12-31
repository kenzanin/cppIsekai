local c = require("common")
local BASE = c.BASE
local trim = c.trim
local unescape = c.unescape
local strip_html = c.strip_html
local http_req = c.http_req
local find_all = c.find_all
local find1 = c.find1
return function(params)
  local composite = params.id or ""
  local slug, cid = composite:match("^([^:]+):(.+)$")
  if not slug or not cid then
    return { ok = false, error = "gdscans: chapter id must be slug:chapterId, got " .. tostring(params.id) }
  end
  local body, err = http_req(BASE .. "/manga/" .. slug .. "/" .. cid .. "/")
  if err ~= nil then
    return { ok = false, error = err }
  end

  local out = {}
  local srcs = host.html.attr(body, "img.wp-manga-chapter-img", "data-src")
  if #srcs == 0 then
    srcs = host.html.attr(body, "img.wp-manga-chapter-img", "src")
  end
  for _, s in ipairs(srcs) do
    local url = trim(s)
    if url ~= "" then
      out[#out + 1] = url
    end
  end
  if #out == 0 then
    -- fallback: any img with WP-manga/data
    for _, m in ipairs(find_all(body, [[<img[^>]*src="([^"]*WP-manga/data[^"]*)"]])) do
      out[#out + 1] = trim(m[2])
    end
  end
  if #out == 0 then
    return { ok = false, error = "gdscans: no pages for " .. composite }
  end
  return { ok = true, data = out }
end
