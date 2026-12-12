-- Verbatim pure-crypto blocks from plugins_dev/lua/mkissa/common.lua, isolated
-- from HTTP so the AA-crypto chain is golden-tested hermetically: the mask
-- derivation from the four bundle fragments, the boot HMAC chain, the aaReq
-- iv/ts math, and the tobeparsed envelope split.
local BUILD_ID = "194"
local EPOCH = 5
local BOOT_PREFIX = "5QBMvTG:"
local SALT_MUL, SALT_ADD = 178, 186
local FRAG_MUL, FRAG_ADD = 102, 196
local VM = { "NKe0NQ0FK68=", "3Lk7k/fAQC8=", "444mAPtxkZ0=", "FQ4enDwLmf8=" }

local function b64_hex(s)
  local raw = host.codecs.base64_decode(s)
  if not raw then
    return nil
  end
  return host.codecs.hex_encode(raw)
end

local function raw_of(h)
  return host.codecs.hex_decode(h)
end

local function hex_of(raw)
  return host.codecs.hex_encode(raw)
end

local function xor_hex(a_h, b_h)
  local a, b = raw_of(a_h), raw_of(b_h)
  if not a or not b or #a ~= #b then
    return nil
  end
  local out = {}
  for i = 1, #a do
    out[i] = string.char(string.byte(a, i) ~ string.byte(b, i))
  end
  return hex_of(table.concat(out))
end

local function dT_byte(i)
  local s = BUILD_ID
  local pos = (i % #s) + 1
  local c = string.byte(s, pos) or 0
  return c ~ ((i * SALT_MUL + SALT_ADD) % 256)
end

local function derive_mask()
  local hexes = {}
  for l = 1, 4 do
    hexes[l] = b64_hex(VM[l])
    if not hexes[l] or #hexes[l] ~= 16 then
      return nil, "mask fragment " .. l .. " undecodable"
    end
  end
  local raw = {}
  for l = 0, 3 do
    for f = 0, 7 do
      local idx = l * 8 + f
      local frag = string.byte(raw_of(hexes[l + 1]), f + 1)
      local t = dT_byte(idx)
      local salt = (l * FRAG_MUL + f * FRAG_ADD) % 256
      raw[idx + 1] = string.char(frag ~ t ~ salt)
    end
  end
  return hex_of(table.concat(raw))
end

local function boot_token(mask_hex, host_name)
  local inner = host.crypto.hmac_sha256_hex(BOOT_PREFIX .. BUILD_ID, raw_of(mask_hex))
  if not inner then
    return nil, "boot hmac inner failed"
  end
  local host_clean = tostring(host_name or "mkissa.to"):gsub("^www%.", "")
  local join = table.concat({ "k9", "mkissa", tostring(EPOCH), BUILD_ID, host_clean }, "/")
  return host.crypto.hmac_sha256_hex(join, raw_of(inner))
end

-- aaReq iv: SHA-256("epoch:buildId:qh:ts:lane")[0..12]; ts is the 5-min slot in
-- seconds (ms when embedded in the payload). Exposed for golden math.
local function aa_iv(now)
  local ts = math.floor((now or 0) / 300) * 300
  local qh = "d5de96b785ca8e8b94aaeec261a864ed5d58be45e671585dbc9a4421824d6d0d"
  local dig = host.crypto.sha256_hex(EPOCH .. ":" .. BUILD_ID .. ":" .. qh .. ":" .. ts .. ":k9")
  return dig:sub(1, 24), ts
end

-- tobeparsed envelope split: ver1 | iv12 | ct | tag16.
local function split_envelope(b64)
  local raw = host.codecs.base64_decode(b64)
  if not raw or #raw < 30 or string.byte(raw, 1) ~= 1 then
    return nil
  end
  return {
    iv_hex = hex_of(raw:sub(2, 13)),
    ct_hex = hex_of(raw:sub(14, #raw - 16)),
    tag_hex = hex_of(raw:sub(#raw - 15)),
  }
end

function handle(req)
  local p = req.params or {}
  if req.method == "mask" then
    local m = derive_mask()
    return { ok = m ~= nil, data = { mask = m } }
  end
  if req.method == "boot" then
    local m = derive_mask()
    local t = boot_token(m, p.host or "mkissa.to")
    return { ok = t ~= nil, data = { boot = t } }
  end
  if req.method == "lane_key" then
    local m = derive_mask()
    local part = b64_hex(p.part_b)
    local key = xor_hex(part, m)
    return { ok = key ~= nil, data = { key = key } }
  end
  if req.method == "aa_iv" then
    local iv, ts = aa_iv(tonumber(p.now) or 0)
    return { ok = true, data = { iv = iv, ts = ts } }
  end
  if req.method == "split" then
    local e = split_envelope(p.blob or "")
    if not e then
      return { ok = false, error = "envelope malformed" }
    end
    return { ok = true, data = e }
  end
  if req.method == "roundtrip" then
    -- host encrypt core + decrypt core round-trip on a fixed vector.
    local iv = "000102030405060708090a0b"
    local key = host.crypto.sha256_hex("mkissa-key")
    local ct_h = host.crypto.aes_gcm_encrypt(iv, p.pt or "hello mkissa", key)
    if not ct_h then
      return { ok = false, error = "encrypt failed" }
    end
    local full = raw_of(ct_h)
    local ct = full:sub(1, #full - 16)
    local tag = full:sub(#full - 15)
    local pt = host.crypto.aes_gcm_decrypt(iv, hex_of(ct), hex_of(tag), key)
    return { ok = pt == (p.pt or "hello mkissa"), data = { pt = pt } }
  end
  return { ok = false, error = "unknown method " .. tostring(req.method) }
end
