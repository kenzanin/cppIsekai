-- xcomic pages: GET /chapter/<cid> SSR page embeds the full ordered image URL
-- list (hosts iNN.imgNNN.org, webp). Site Referer is required on the image
-- fetches and is set host-side via image_referer.
local c = require("common")

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = false, error = "pages: no id" }
  end
  local h, err = c.body(c.SITE .. "/chapter/" .. id)
  if not h then
    return { ok = false, error = "pages: " .. err }
  end
  local out = {}
  for u in h:gmatch('https://i%d+%.img0%d+%.org/[^"\\ ]+%.webp') do
    out[#out + 1] = u
  end
  if #out == 0 then
    return { ok = false, error = "pages: no images found for " .. id }
  end
  return { ok = true, data = out }
end
