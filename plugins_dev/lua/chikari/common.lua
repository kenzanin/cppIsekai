-- chikari.moe: SvelteKit site over a plain REST API (no signing, no CF gate).
-- Verified live 2026-12-12: a Chrome UA + site Referer is all the API wants;
-- covers/pages live on a separate CDN (cdn.chikari.moe / cdn.irakich.st) and
-- only need the site referer.
local SITE = "https://chikari.moe"
local API = SITE .. "/api"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/143.0.0.0 Safari/537.36"

local function get(url)
  return host.http.fetch(url, {
    headers = {
      ["User-Agent"] = UA,
      ["Accept"] = "*/*",
      ["Referer"] = SITE .. "/",
    },
    accept = "application/json",
  })
end

local function get_json(url)
  local res, err = get(url)
  if err ~= nil or not res or res.status ~= 200 then
    return nil, "status " .. tostring(err or (res and res.status) or 0)
  end
  local ok, body = pcall(json.decode, res.body)
  if not ok or type(body) ~= "table" then
    return nil, "malformed body"
  end
  return body
end

-- number -> stable chapter id string ("0.5" stays "0.5", 5.0 becomes "5")
local function ch_str(n)
  local f = math.floor(n)
  if n == f then
    return tostring(f)
  end
  return tostring(n)
end

local function fmt_num(n)
  local f = math.floor(n)
  if n == f then
    return string.format("%d", f)
  end
  return string.format("%g", n)
end

return {
  SITE = SITE,
  API = API,
  UA = UA,
  get = get,
  get_json = get_json,
  ch_str = ch_str,
  fmt_num = fmt_num,
}
