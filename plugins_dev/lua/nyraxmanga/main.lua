-- handler wiring
local methods = {
  search = require("search"),
  detail = require("detail"),
  chapters = require("chapters"),
  pages = require("pages"),
  genres = require("genres_action"),
}

function handle(req)
  local fn = methods[req.method]
  if fn == nil then
    return { ok = false, error = "unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
