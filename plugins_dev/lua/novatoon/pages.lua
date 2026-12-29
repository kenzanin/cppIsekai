local c = require("common")
local BASE = c.BASE
local trim = c.trim
local cap = c.cap
local http_body = c.http_body
return function(params)
  local path = tostring(params.id or "")
  -- support full URL or chapter slug
  local url = path:find("^https?://") and path or (BASE .. "/" .. path .. "/")
  local body = http_body(url)
  if not body then return { ok = false, error = "reader fetch failed" } end

  local run = cap([[(?s)ts_reader\.run\((\{.*?\})\)]], body) or ""
  local imgblock = cap([=[(?s)"images"\s*:\s*\[(.*?)\]]=], run) or ""

  local out = {}
  for _, m in ipairs(host.re2.find_all([["(https?:[^"]+?\.(?:webp|jpg|jpeg|png|avif)[^"]*)"]], imgblock)) do
    local src = trim((m[2] or ""):gsub("\\/", "/"))
    if src ~= "" then out[#out + 1] = src end
  end
  if #out == 0 then
    -- fallback: <img class="ts-main-image" src=...> / readerarea
    local area = cap([[(?s)<div[^>]*id="readerarea"[^>]*>(.*?)</div>\s*<]], body) or body
    for _, m in ipairs(host.re2.find_all([[<img[^>]+(?:src|data-src)="([^"]+)"]], area)) do
      local src = trim(m[2] or "")
      if src:find("^https?://") and not src:find("loading") then out[#out + 1] = src end
    end
  end
  if #out == 0 then return { ok = false, error = "no pages for " .. path } end
  return { ok = true, data = out }
end
