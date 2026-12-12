-- 4ucomics: private JSON API v1 behind Cloudflare (the HTML shell is a JS
-- SPA). /api/v1 answers raw JSON to the okhttp4 profile -- Cloudflare leaves
-- the API path unchallenged while the HTML shell stays gated, so no headless
-- renderer is needed here (findings-okhttp-profile-vs-cloudflare). Page/cover
-- CDNs vary per title and some (mangadot.net) sit behind CF too: every image
-- URL is wrapped in the site's own /api/v1/img proxy, fetched by the host
-- with the manifest `image_engine` impersonation profile.
-- Envelope { ok, data | error }; canonical manga fields per the mangafire plugin.
local API = "https://4ucomics.com/api/v1"

local function proxy_img(u)
  if type(u) ~= "string" or u == "" then
    return u
  end
  return API .. "/img?url=" .. host.url_encode(u)
end

-- Host vocabulary is the single source of truth (host.text.normalize_status);
-- the site sends anilist-style words (RELEASING/FINISHED/...), first wins.
local function status_of(list)
  for _, s in ipairs(list or {}) do
    local st = host.text.normalize_status(tostring(s))
    if st ~= "unknown" then
      return st
    end
  end
  return "unknown"
end

local function get_json(path)
  local body, ferr = host.http.fetch_body(API .. path, { profile = "ok_http4_12", timeout_ms = 60000 })
  if body == nil then
    return nil, ferr
  end
  if body:sub(1, 1) == "<" then
    -- CF started challenging /api/v1 again: this error is the signal to flip
    -- the pin back to lightpanda (decisions/renderer-fetch-engines).
    return nil, "4ucomics: html instead of json"
  end
  local ok, data = pcall(json.decode, body)
  if not ok or type(data) ~= "table" then
    return nil, "4ucomics: invalid JSON"
  end
  return data, nil
end

local function number_of(name)
  local n = host.text.chapter_num(tostring(name or ""))
  if n == nil or n ~= n then
    return 0
  end
  return n
end

return {
  API = API,
  proxy_img = proxy_img,
  status_of = status_of,
  get_json = get_json,
  number_of = number_of,
}
