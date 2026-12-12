-- mkissa chapters: one inline POST /api (no lane token needed — verified live)
-- returns the whole manga; availableChaptersDetail.sub is the complete chapter
-- string list including decimals ("18.5", "2.1"). Chapter id mirrors the site
-- route: /manga/<id>/chapter-<ch>-sub.
local c = require("common")

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = true, data = {} }
  end
  local body = json.encode({
    query = 'query($id:String!){manga(_id:$id){_id availableChaptersDetail}}',
    variables = { id = id },
  })
  local res, err = host.http.fetch(c.API, {
    method = "POST",
    body = body,
    headers = {
      ["Content-Type"] = "application/json",
      ["Origin"] = "https://mkissa.to",
      ["Referer"] = "https://mkissa.to/",
      ["x-build-id"] = c.BUILD_ID,
    },
    accept = "application/json",
  })
  if err ~= nil or not res or res.status ~= 200 then
    return { ok = false, error = "chapters status " .. tostring(err or (res and res.status) or 0) }
  end
  local ok, parsed = pcall(json.decode, res.body)
  if not ok or type(parsed) ~= "table" or type((parsed.data or {}).manga) ~= "table" then
    return { ok = false, error = "chapters: malformed response" }
  end
  local detail = parsed.data.manga.availableChaptersDetail or {}
  local strings = detail.sub or {}
  local out = {}
  for _, s in ipairs(strings) do
    local num = tonumber(s)
    if num then
      out[#out + 1] = {
        id = id .. "/chapter-" .. tostring(s) .. "-sub",
        number = num,
        title = "Chapter " .. tostring(s),
        release_at = 0, -- per-chapter dates need one signed request each (D4)
        pages = 0,
      }
    end
  end
  table.sort(out, function(a, b)
    return a.number < b.number
  end)
  return { ok = true, data = out }
end
