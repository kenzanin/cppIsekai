-- DeHentai plugin (app.dehentai.com). The site is a Qwik SPA; the HAR only
-- captured the shell, so the real data API was recovered from its JS bundles:
-- https://api.dehentai.com/v1. Every call needs Referer: https://app.dehentai.com/
-- (or Origin); without it the API answers {"message":"Access denied"}.
local API = "https://api.dehentai.com/v1"
local SITE = "https://app.dehentai.com"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/143.0.0.0 Safari/537.36"

local function url_encode(s)
  return tostring(s or ""):gsub("[^%w%.%-~_]", function(c)
    return string.format("%%%02X", c:byte())
  end)
end

-- GET <path> -> decoded JSON table, or nil,err.
local function get_json(path)
  local res, err = host.http.fetch(API .. path, {
    headers = {
      ["User-Agent"] = UA,
      ["Accept"] = "application/json",
      ["Referer"] = SITE .. "/",
      ["Nc-Session-Id"] = "cppisekai",
    },
  })
  if err ~= nil or not res or res.status ~= 200 then
    return nil, "api status " .. tostring(err or (res and res.status) or 0)
  end
  local ok, doc = pcall(json.decode, res.body)
  if not ok or type(doc) ~= "table" then
    return nil, "api: bad json"
  end
  return doc
end

-- Cover paths are absolute on the API's media host.
local function cover_of(book)
  if not book or not book.cover or book.cover == "" then
    return ""
  end
  local cover = book.cover
  if cover:match("^https?://") then
    return cover
  end
  return (book.host or "https://media.dehentai.com") .. cover
end

local function split_tags(s)
  local out = {}
  for t in tostring(s or ""):gmatch("[^|]+") do
    if t ~= "" then
      out[#out + 1] = t
    end
  end
  return out
end

return {
  API = API,
  SITE = SITE,
  get_json = get_json,
  cover_of = cover_of,
  split_tags = split_tags,
  url_encode = url_encode,
}
