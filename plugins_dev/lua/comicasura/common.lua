-- comicasura (comicasura.net): Laravel server-rendered HTML, no JSON API.
-- Port of goIsekai examples/plugins/wasm/comicasura_odin (Odin) to the cppIsekai
-- Lua host ABI. Load-bearing site behaviours kept from the source header:
--   * covers attach by thumb FILENAME == slug, never by position (a quarter of
--     the catalogue has no thumb; zipping would shift covers onto wrong titles)
--   * chapter labels derive from the id ("chapter-28-1" -> "Chapter 28.1");
--   only first/last list entries carry a title attribute
--   * reader images are hotlink-protected: 403 without our Referer, hence the
--     header on every request + image_referer in main.json
local BASE = "https://comicasura.net"

local OPTS = {
  headers = { ["Referer"] = BASE .. "/" },
}

local function http_req(url, extra)
  if extra then
    for k, v in pairs(extra) do
      OPTS.headers[k] = v
    end
  end
  return host.http.fetch_body(url, OPTS) -- (body, err); nil body unless 200
end

-- re2 find_all; nil on bad pattern so callers can skip the block.
local function find_all(body, pattern)
  local ok, res = pcall(host.re2.find_all, pattern, tostring(body or ""))
  if not ok then
    return nil
  end
  return res
end

local function find1(body, pattern)
  local ok, res = pcall(host.re2.capture, pattern, tostring(body or ""))
  if not ok then
    return nil
  end
  return res
end

-- "one-piece-fan-letter" -> "One Piece Fan Letter" (label fallback)
local function titlecase(slug)
  return (slug:gsub("%a[%a']*", function(w)
    return w:sub(1, 1):upper() .. w:sub(2):lower()
  end))
end

-- "<slug>.webp" from ".../thumb/<slug>.webp"
local function basename_slug(url)
  local base = url:match("([^/]+)$") or ""
  return base:match("^(.+)%.[a-z]+$") or base
end

-- composite chapter id "<slug>:<chapter-slug>" -> parts
local function split_id(id)
  local slug, ch = tostring(id or ""):match("^(.-):(.+)$")
  return slug, ch
end

return {
  BASE = BASE,
  http_req = http_req,
  find_all = find_all,
  find1 = find1,
  titlecase = titlecase,
  basename_slug = basename_slug,
  split_id = split_id,
}
