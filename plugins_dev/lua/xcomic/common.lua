-- xcomic.me: Qwik SSR aggregator (mangabaka-backed reader). No JSON API, no CF
-- gate; a Chrome UA is enough. Data is scraped from server-rendered HTML:
-- search cards, the chapter list on /source/<srcId> (HTML links), and page
-- image URLs straight off the /chapter/<cid> page.
local SITE = "https://xcomic.me"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/143.0.0.0 Safari/537.36"

local function get(url)
  return host.http.fetch(url, {
    headers = {
      ["User-Agent"] = UA,
      ["Accept"] = "text/html,*/*",
      ["Referer"] = SITE .. "/",
    },
  })
end

-- decode the handful of entities the SSR pages emit
local ents = { ["&lt;"]="<", ["&gt;"]=">", ["&quot;"]='"', ["&#39;"]="'", ["&apos;"]="'", ["&amp;"]="&" }
local function unescape(s)
  return (s:gsub("&#?%w+;", ents):gsub("&amp;", "&"))
end

-- fetch and return body, or nil,err
local function body(url)
  local res, err = get(url)
  if err ~= nil or not res or res.status ~= 200 then
    return nil, "status " .. tostring(err or (res and res.status) or 0)
  end
  return res.body
end

return {
  SITE = SITE,
  UA = UA,
  get = get,
  body = body,
  unescape = unescape,
}
