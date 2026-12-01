local c = require("common")
local INDEX = c.INDEX
local http_req = c.http_req
local genre_ids = c.genre_ids

-- Names come from the index filter form (same table search filters by id);
-- the detail page only links genre slugs, which the filter form does not take.
return function()
  local body, err = http_req(INDEX .. "?mdxr_index=1")
  if err ~= nil then
    return { ok = false, error = err }
  end
  local names = {}
  for name in pairs(genre_ids(body)) do
    names[#names + 1] = name
  end
  table.sort(names)
  return { ok = true, data = names }
end
