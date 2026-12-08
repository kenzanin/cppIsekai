local c = require("common")
local BASE = c.BASE
local http_req = c.http_req
local find1 = c.find1
return function(params)
  local slug = params.id or ""
  local empty = {
    id = slug,
    name = "",
    cover = "",
    status = "unknown",
    tags = {},
    release_at = 0,
    description = "",
    authors = {},
    artists = {},
    url = BASE .. "/manga/" .. slug .. "/",
  }
  if slug == "" then
    return { ok = true, data = empty }
  end

  local body, err = http_req(BASE .. "/manga/" .. slug .. "/")
  if err ~= nil then
    return { ok = false, error = err }
  end

  local cover_block = find1(body, [[(?s)class="summary_image".*?</a>]]) or ""
  local cover = host.text.trim(find1(cover_block, [[\ssrc="([^"]+)"]]) or "")

  local tblock = find1(body, [[(?s)class="post-title[^"]*">(.*?)</div>]]) or ""
  local title = host.text.unescape(host.text.trim(find1(tblock, [[(?s)<h[1-6][^>]*>(.*?)</h[1-6]>]]) or ""))

  local gblock = find1(body, [[(?s)class="genres-content">(.*?)</div>]]) or ""
  local tags = {}
  for _, g in ipairs(host.re2.find_all([[<a[^>]*>([^<]+)</a>]], gblock)) do
    local name = host.text.unescape(host.text.trim(g[2] or ""))
    if name ~= "" then
      tags[#tags + 1] = name
    end
  end

  local status = "unknown"
  local raw_status = find1(body, [[(?s)Status\s*</h5>.*?class="summary-content">\s*([^<]+)]])
  if raw_status then
    status = host.text.normalize_status(raw_status)
  end

  -- The description block sits under description-summary; the earlier
  -- summary__content hit in the page is the theme's inline CSS, so anchor on
  -- the div and fall back to the bare block only when it is absent.
  local dblock = find1(body, [[(?s)<div class="summary__content[^"]*">(.*?)</div>]]) or ""
  local description = host.text.strip_html(dblock):gsub("%s+", " ")

  local data = empty
  data.name = title
  data.cover = cover
  data.status = status
  data.tags = tags
  data.description = description
  return { ok = true, data = data }
end
