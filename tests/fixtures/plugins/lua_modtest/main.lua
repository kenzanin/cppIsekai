local util = require("lib.util")
function handle(req)
  if req.method == "ping" then
    return { ok = true, data = { doubled = util.double(21), msg = util.MSG } }
  end
  if req.method == "empty_search" then
    -- regression: empty Lua table must serialize as [] not {} (DGUI search
    -- rejects data.items == {} as "Missing items array in search response")
    return { ok = true, data = { items = {}, total = 0 } }
  end
  return { ok = false, error = "unknown method" }
end
