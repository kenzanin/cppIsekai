-- DeHentai pages: /books/<gid>/pages -> {host, pages:[...]}. The API already
-- returns the reading order; prefix each path with host and stop.
local c = require("common")

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = false, error = "pages: no id" }
  end
  local doc, err = c.get_json("/books/" .. c.url_encode(id) .. "/pages")
  if not doc then
    return { ok = false, error = "pages: " .. err }
  end
  local host_ = doc.host or "https://media.dehentai.com"
  local out = {}
  for _, p in ipairs(doc.pages or {}) do
    if p and p ~= "" then
      out[#out + 1] = p:match("^https?://") and p or (host_ .. p)
    end
  end
  if #out == 0 then
    return { ok = false, error = "pages: no images for " .. id }
  end
  return { ok = true, data = out }
end
