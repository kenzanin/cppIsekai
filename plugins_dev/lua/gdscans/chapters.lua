local c = require("common")
local BASE = c.BASE
local trim = c.trim
local unescape = c.unescape
local strip_html = c.strip_html
local http_req = c.http_req
local chapter_num = c.chapter_num
local find_all = c.find_all
local find1 = c.find1
return function(params)
  local slug = params.id or ""
  if slug == "" then
    return { ok = true, data = {} }
  end
  local body, err = http_req(BASE .. "/manga/" .. slug .. "/ajax/chapters/?t=1", {
    method = "POST",
    body = "",
    headers = { ["X-Requested-With"] = "XMLHttpRequest", ["Content-Type"] = "application/x-www-form-urlencoded" },
  })
  if err ~= nil then
    return { ok = false, error = err }
  end
  if not body or #body == 0 then
    return { ok = false, error = "empty body" }
  end

  local out, seen = {}, {}
  local matches = find_all(body, [[href="(https://gdscans.com/manga/[^"]+/ch-[^"]+/)"]])
  for _, m in ipairs(matches) do
    local href = m[2]
    local cid = find1(href, [[/([^/]+)/?$]])
    if cid and not seen[cid] then
      seen[cid] = true
      -- extract label: text after the closing > of the anchor
      local pos = body:find(href, 1, true)
      local label = cid
      if pos then
        local gt = body:find(">", pos)
        if gt then
          local lt = body:find("<", gt + 1)
          if lt then
            label = trim(body:sub(gt + 1, lt - 1))
          end
        end
      end
      if label == "" then label = cid end
      out[#out + 1] = {
        id = slug .. ":" .. cid,
        number = chapter_num(label),
        title = label,
        release_at = 0,
        pages = 0,
      }
    end
  end

  table.sort(out, function(a, b)
    return (a.number or 0) < (b.number or 0)
  end)
  if #out == 0 then
    return { ok = false, error = "no chapters parsed; body len=" .. tostring(#body) }
  end
  return { ok = true, data = out }
end
