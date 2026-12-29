local c = require("common")
local BASE = c.BASE
local trim = c.trim
local cap = c.cap
local fetch_detail_body = c.fetch_detail_body
return function(params)
  local slug = tostring(params.id or "")
  local body = fetch_detail_body(slug)
  if not body then return { ok = true, data = { id = slug } } end

  local name = host.text.unescape(trim(cap([[(?s)<h1 class="entry-title"[^>]*>(.*?)</h1>]], body) or ""))
  local thumb = cap([[(?s)<div class="thumb"[^>]*>(.*?)</div>]], body) or ""
  local cover = cap([[data-src="(https?://[^"]+)"]], thumb) or cap([[src="(https?://[^"]+)"]], thumb) or ""

  local author = host.text.unescape(trim(
    cap([[(?s)<b>\s*Author\s*</b>\s*<span>([^<]+)</span>]], body)
    or cap([[(?s)<div class="imptdt">\s*<h1>\s*Author\s*</h1>\s*<i>([^<]+)</i>]], body)
    or cap([[(?s)<td>\s*Author\s*</td>\s*<td[^>]*>([^<]+)</td>]], body)
    or ""))

  local genres, gseen = {}, {}
  local gblock = cap([[(?s)<span class="mgen">(.*?)</span>]], body) or cap([[(?s)Genres?</b>\s*:?(.*?)</div>]], body) or ""
  for _, m in ipairs(host.re2.find_all([[<a[^>]*>([^<]+)</a>]], gblock)) do
    local fname = host.text.unescape(trim(m[2]))
    local fl = fname:lower()
    if fname ~= "" and not gseen[fl] then gseen[fl] = true; genres[#genres + 1] = fname end
  end
  if #genres == 0 then
    for _, m in ipairs(host.re2.find_all([[rel="tag">([^<]+)<]], body)) do
      local fname = host.text.unescape(trim(m[2] or ""))
      local fl = fname:lower()
      if fname ~= "" and not gseen[fl] then gseen[fl] = true; genres[#genres + 1] = fname end
    end
  end

  local status = host.text.normalize_status(trim(
    cap([[(?s)<div class="imptdt">\s*Status\s*<i>([^<]+)</i>]], body)
    or cap([[(?s)<div class="imptdt">\s*<h1>\s*Status\s*</h1>\s*<i>([^<]+)</i>]], body)
    or cap([[(?s)<td>\s*Status\s*</td>\s*<td[^>]*>([^<]+)</td>]], body)
    or ""))

  local dblock = cap([[(?s)entry-content entry-content-single"[^>]*>(.*?)</div>]], body)
    or cap([[(?s)itemprop="description"[^>]*>(.*?)</div>]], body) or ""
  local description = host.re2.replace([[\s+]], " ", host.text.strip_html(dblock))

  return {
    ok = true,
    data = {
      id = slug,
      name = name,
      cover = trim(cover),
      status = status,
      tags = genres,
      release_at = 0,
      description = description,
      authors = author ~= "" and { author } or {},
      artists = {},
      url = BASE .. "/manga/" .. slug .. "/",
    },
  }
end
