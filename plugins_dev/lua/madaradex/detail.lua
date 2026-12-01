local c = require("common")
local http_req = c.http_req
local find1 = c.find1
local abs_url = c.abs_url
local manga_url = c.manga_url

local function text(body, pattern)
  return host.text.unescape(host.text.trim(host.text.strip_html(find1(body, pattern) or "")))
end

-- madaradex-reader detail page: series fields sit in mdxr-* blocks, the
-- chapter list stays <li class="wp-manga-chapter"> (chapters.lua).
return function(params)
  local slug = host.text.trim(tostring(params.id or ""))
  if slug == "" then
    return { ok = true, data = {} }
  end
  local body, err = http_req(manga_url(slug))
  if err ~= nil then
    return { ok = false, error = err }
  end
  if not find1(body, [[id="mdxr-series-title">]]) then
    return { ok = true, data = {} } -- unknown slug / challenge page
  end

  local tags = {}
  for _, g in ipairs(host.re2.find_all([[href="[^"]*/genre/[^"]*"[^>]*>([^<]+)</a>]],
                                       find1(body, [[(?s)data-term-group="genres".*?</section>]]) or "")) do
    local label = host.text.unescape(host.text.trim(g[2] or ""))
    if label ~= "" then
      tags[#tags + 1] = label
    end
  end

  local author = text(body, [[(?s)data-detail-field="author">(.*?)</dd>]])
  local cover = find1(body, [[class="mdxr-series-cover"><img[^>]+src="([^"]+)]]) or ""
  local desc = find1(body, [[(?s)id="mdxr-summary-text">(.*?)<button]]) or ""

  return {
    ok = true,
    data = {
      id = slug,
      name = text(body, [[id="mdxr-series-title">(.*?)</h1>]]),
      cover = cover ~= "" and abs_url(cover) or "",
      status = host.text.normalize_status(text(body, [[(?s)data-detail-field="status">(.*?)</dd>]])),
      tags = tags,
      release_at = 0, -- Madara dates are human strings; no machine date here
      description = host.text.unescape(host.text.trim(host.text.strip_html(desc))):gsub("%s+", " "),
      authors = author ~= "" and { author } or {},
      url = manga_url(slug),
    },
  }
end
