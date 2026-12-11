-- Verbatim blocks of plugins_dev/lua/topmanga/main.lua for the hermetic test
-- (no network): install-id minting/persistence and the composite chapter-id
-- guard in pages().
local function install_id()
  local id = host.storage.get("install_id")
  if id and #id > 0 then
    return id
  end
  local hex = host.crypto.md5_hex(tostring(host.now()) .. ":" .. tostring({}):sub(8))
  id = hex:sub(1, 8) .. "-" .. hex:sub(9, 12) .. "-4" .. hex:sub(14, 16) .. "-"
    .. hex:sub(17, 20) .. "-" .. hex:sub(21, 32)
  host.storage.set("install_id", id)
  return id
end

local function split_chapter(composite)
  local slug, number = tostring(composite or ""):match("^([^:]+):(.+)$")
  return slug, number
end

local M = {
  install_id = function()
    return { ok = true, data = { id = install_id() } }
  end,
  split_chapter = function(p)
    local slug, number = split_chapter(p.id)
    if not slug then
      return { ok = false, error = "topmanga: chapter id must be slug:number, got " .. tostring(p.id) }
    end
    return { ok = true, data = { slug = slug, number = number } }
  end,
}

function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "topmanga-probe: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end
