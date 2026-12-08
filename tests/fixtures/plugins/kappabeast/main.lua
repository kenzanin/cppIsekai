-- Verbatim blocks from plugins_dev/lua/kappabeast/main.lua, isolated from
-- their HTTP fetches so the two rules that are easy to get wrong are testable
-- hermetically: the id shape (slug vs documentId) and the page-url rewrite.
local function slug_of(id)
  return tostring(id or ""):gsub("^https?://[^/]+", ""):gsub("^/+", ""):gsub("^series/", ""):gsub("[?#].*$", ""):gsub("/+$", "")
end

-- The site's reader rewrites /s<width>/ to /s0/ for full resolution; the
-- plugin does the same, so stored page urls are always the full-size ones.
local function page_urls(html)
  local out, seen = {}, {}
  for u in tostring(html or ""):gmatch('src="([^"]+)"') do
    u = u:gsub("/s%d+/", "/s0/")
    if u ~= "" and not seen[u] then
      seen[u] = true
      out[#out + 1] = u
    end
  end
  return out
end

function handle(req)
  local p = req.params or {}
  if req.method == "slug_of" then
    return { ok = true, data = { slug = slug_of(p.id or "") } }
  end
  if req.method == "page_urls" then
    return { ok = true, data = page_urls(p.html or "") }
  end
  return { ok = false, error = "unknown method" }
end
