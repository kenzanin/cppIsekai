-- Nyrax Manga (https://nyraxmanga.com): MangaThemesia theme (bsx cards, ts_reader, eph-num chapters).
local BASE = "https://nyraxmanga.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/138.0.0.0 Safari/537.36"

local function trim(s) return host.text.trim(tostring(s or "")) end
local function cap(pat, s, n) return host.re2.find(pat, tostring(s or ""))[n or 2] end

local function http_body(url)
  local b = host.http.fetch_body(url, { headers = { ["User-Agent"] = UA, ["Accept"] = "text/html,*/*" }, timeout_ms = 30000 })
  if b == nil or b == "" then return nil end
  return b
end

local function fetch_detail_body(slug)
  local body = http_body(BASE .. "/manga/" .. slug .. "/")
  if body and cap([[entry-title]], body, 1) then return body end
  return http_body(BASE .. "/" .. slug .. "/") or body
end

return { BASE = BASE, trim = trim, cap = cap, http_body = http_body, fetch_detail_body = fetch_detail_body }
