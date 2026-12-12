-- require() resolves through the shared-lib fallback (fixtures/plugins_lib),
-- the same transport plugins_dev/lib/{solomanga,mangacatalog}.lua use.
local ml = require("mangalabel")

function handle(req)
  local p = req.params or {}
  if req.method == "split" then
    local label, tail = ml.split(tostring(p.label or ""))
    return { ok = true, data = { label = label, tail = tail } }
  end
  if req.method == "release_at" then
    -- now is injected so the epoch assertion is stable across runs.
    return { ok = true, data = { epoch = ml.release_at(tostring(p.tail or ""), p.now or 0) } }
  end
  if req.method == "number" then
    return { ok = true, data = { number = ml.number(tostring(p.label or "")) } }
  end
  return { ok = false, error = "unknown method " .. tostring(req.method) }
end
