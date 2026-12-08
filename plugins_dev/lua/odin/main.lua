-- odin: handler wiring (per-action modules, mangasushi layout).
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
    return { ok = false, error = "odin: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
