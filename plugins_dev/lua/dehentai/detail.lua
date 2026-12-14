-- DeHentai detail: GET /books/<gid>. The site publishes no status, so the
-- host-side vocabulary resolves it to "unknown" as usual.
local c = require("common")

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = false, error = "detail: no id" }
  end
  local b, err = c.get_json("/books/" .. c.url_encode(id))
  if not b then
    return { ok = false, error = "detail: " .. err }
  end
  return {
    ok = true,
    data = {
      id = b.gid or id,
      name = b.title or "",
      cover = c.cover_of(b),
      status = "unknown",
      tags = c.split_tags(b.tags),
      release_at = host.text.date_epoch(tostring(b.dt or "")) or 0,
      description = host.text.clean(tostring(b.description or "")),
      authors = {},
      artists = {},
      url = b.url ~= "" and b.url or (c.SITE .. "/hentai/" .. (b.gid or id)),
      chapters = 1,
    },
  }
end
