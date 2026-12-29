local c = require("common")
local BASE = c.BASE
local http_body = c.http_body
local cap = c.cap
local trim = c.trim
return function(params)
  local body = http_body(BASE .. "/manga/")
  if not body then return { ok = false, error = "genres fetch failed" } end
  local out, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li[^>]*>.*?<input[^>]*name="genre\[\]"[^>]*value="([^"]+)".*?<label[^>]*>([^<]+)</label>]], body)) do
    local slug = trim(m[2] or "")
    local name = trim(host.text.unescape(m[3] or ""))
    if slug ~= "" and name ~= "" and not seen[slug] then
      seen[slug] = true
      out[#out + 1] = name
    end
  end
  -- fallback: collect from links
  if #out == 0 then
    for _, m in ipairs(host.re2.find_all([[href="[^"]*/genres/([^/"]+)/?"[^>]*>([^<]+)<]], body)) do
      local slug = trim(m[2] or ""); local name = trim(host.text.unescape(m[3] or ""))
      if slug ~= "" and name ~= "" and not seen[slug] then seen[slug]=true; out[#out+1]=name end
    end
  end
  table.sort(out)
  return { ok = true, data = out }
end
