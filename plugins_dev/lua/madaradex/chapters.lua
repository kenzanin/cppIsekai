local c = require("common")
local BASE = c.BASE
local AJAX = c.AJAX
local MANGA_PATH = c.MANGA_PATH
local auth_done = c.auth_done
local warm_auth = c.warm_auth
local http_req = c.http_req
local find1 = c.find1
local abs_url = c.abs_url
local manga_url = c.manga_url
local img_src = c.img_src
local genre_map = c.genre_map
return function(params)
  local slug = host.text.trim(tostring(params.id or ""))
  if slug == "" then
    return { ok = true, data = {} }
  end
  local body, err = http_req(manga_url(slug))
  if err ~= nil then
    return { ok = false, error = err }
  end

  local chapters, seen = {}, {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li[^>]*class="wp-manga-chapter[^"]*"[^>]*>(.*?)</li>]], body)) do
    local li = m[1]
    local href = find1(li, [[href="([^"]+)"]])
    local cid = href and find1(href, [[/([^/]+)/?$]])
    if href and cid and cid ~= "" and not seen[cid] then
      seen[cid] = true
      -- reader theme ships machine fields: data-chapter-number/-release
      local label = find1(li, [[data-original-chapter-name="([^"]+)]]) or ""
      local num = tonumber(find1(li, [[data-chapter-number="([\d.]+)]]) or "") or host.text.chapter_num(label) or 0
      local stamp = tonumber(find1(li, [[data-chapter-release="(\d+)]]) or "") or 0
      chapters[#chapters + 1] = {
        id = slug .. ":" .. cid,
        number = num,
        title = label ~= "" and label or ("Chapter " .. tostring(num)),
        release_at = stamp,
        pages = 0,
      }
    end
  end
  table.sort(chapters, function(a, b)
    return (a.number or 0) < (b.number or 0)
  end)
  return { ok = true, data = chapters }
end
