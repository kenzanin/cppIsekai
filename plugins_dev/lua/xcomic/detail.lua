-- xcomic detail: GET /title/<tid> SSR page. Title/cover/description from the
-- HTML head + cards; full chapter list lives on the source page (fetched by
-- chapters()). Status from the qwik/state blob ("completed"/"releasing").
local c = require("common")

local function pick(h, pat)
  return h:match(pat)
end

return function(params)
  local id = params.id or ""
  if id == "" then
    return { ok = false, error = "detail: no id" }
  end
  local h, err = c.body(c.SITE .. "/title/" .. id)
  if not h then
    return { ok = false, error = "detail: " .. err }
  end

  local name = pick(h, '<h1[^>]*>%s*<span[^>]*>([^<]+)</span>')
    or pick(h, '<a href="/title/[a-z0-9]+"[^>]*class="link link%-hover">([^<]+)</a>')
    or ""
  local cover = pick(h, '<img alt="[^"]*" src="(/_f/[^"]+)"') or ""
  local status = pick(h, '"uploadStatus",0,"([^"]*)"') or ""
  local year = pick(h, '"year",0,(%d{4})') or ""
  -- meta description carries the synopsis (whole blob, entities included);
  -- the qwik state holds the same text at a shifting index, so prefer the tag.
  local desc = pick(h, '<meta name="description" content="([^"]*)"')
    or pick(h, '"description",0,"content",%d+,"([^"]*)"')
    or ""

  return {
    ok = true,
    data = {
      id = id,
      name = c.unescape(name),
      cover = cover ~= "" and (c.SITE .. cover) or "",
      status = host.text.normalize_status(status),
      tags = {},
      release_at = year,
      authors = {},
      description = host.text.clean(c.unescape(desc)),
      url = c.SITE .. "/title/" .. id,
      chapters = 0,
    },
  }
end
