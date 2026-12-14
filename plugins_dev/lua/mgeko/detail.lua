-- Mgeko detail: /manga/<slug>/ carries title, cover, status, author, genre
-- chips and the description. The description paragraph repeats site boilerplate
-- ("... is a Manga/Manhwa/Manhua in english language ..."), so the summary is
-- what follows the literal "The Summary is" marker.
local c = require("common")

return function(params)
  local slug = params.id or ""
  if slug == "" then
    return { ok = false, error = "detail: no id" }
  end
  local url = c.series_url(slug)
  local body, err = c.get(url)
  if not body then
    return { ok = false, error = "detail: " .. err }
  end
  local f = c.detail_fields(body)
  local summary = f.description:match("The Summary is%s*(.*)$")
  return { ok = true, data = {
    id = slug,
    name = f.name,
    cover = f.cover,
    status = f.status,
    tags = f.tags,
    authors = f.authors,
    artists = {},
    description = summary ~= nil and c.clean(summary) or f.description,
    release_at = 0,
    url = url,
  } }
end
