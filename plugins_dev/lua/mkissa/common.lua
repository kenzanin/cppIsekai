-- mkissa.to plugin: AllAnime-family SPA (SvelteKit) over GraphQL api.mkissa.net.
-- Reverse-engineered from the site bundle (2026-12-12, buildId 194) and verified
-- live end-to-end. Two transports:
--   plain  - search + manga detail are persisted-query GETs, JSON in, nothing signed
--   crypto - chapterPages is AA-crypto protected: a per-build lane key must be
--            derived from a bootstrap endpoint (HMAC boot token), every request
--            carries an encrypted aaReq attestation, and the payload comes back
--            AES-256-GCM encrypted in data.tobeparsed.
-- The full chain runs on the host crypto cores (sha256/hmac/gcm are hex-in);
-- raw byte plumbing lives here.
local API = host.plugin.param("api") or "https://api.mkissa.net/api"
local IMG_CDN = host.plugin.param("img_cdn") or "https://aln.youtube-anime.com/"

-- ── constants from the obfuscated bundle (each verified against runtime output) ──
local BUILD_ID = "194" -- bundle build; rotates with site deploys, re-derive then
local EPOCH = 5 -- bootstrap epoch at capture time
local BOOT_PREFIX = "5QBMvTG:" -- gT(): _l().bootPrefix
local KEY_GROUP = "mkissa" -- AT(hostname): site family key group
local SALT_MUL, SALT_ADD = 178, 186 -- Of.saltMul/saltAdd (dT byte slots)
local FRAG_MUL, FRAG_ADD = 102, 196 -- Of.fragMul/fragAdd (mask byte slots)
local PARTS = { "lane", "group", "epoch", "buildId", "host" } -- Of.parts (pT join)
local QH_CHPAGES = "d5de96b785ca8e8b94aaeec261a864ed5d58be45e671585dbc9a4421824d6d0d"
local QH_MANGA = "a015ad6b39d554548a68c658557761d880ed1907ceb5adfd93fc2ba9bb4b6370"
local QH_SEARCH = "b276e1bd49b2f9718dc8429035fc2f0a979e6027c561c6dd6605cd751a904331"
local PAGE_SIZE = 12

-- The four mask fragments (bundle vm[]); fT = plain base64. These rotate with
-- the build; a mask golden test pins the derivation so rotation is loud.
local VM = { "NKe0NQ0FK68=", "3Lk7k/fAQC8=", "444mAPtxkZ0=", "FQ4enDwLmf8=" }

-- Cached lane state: partB + switchAt from bootstrap, laneKey derived once.
local lane_cache = nil -- { lane = "k9", part_b_hex = ..., switch_at = n, key_hex = ... }

-- ── byte plumbing ──────────────────────────────────────────────────────────

-- raw bytes -> lowercase hex (host.crypto cores want hex in)
local function hex_of(raw)
  return host.codecs.hex_encode(raw)
end

-- lowercase hex -> raw bytes
local function raw_of(h)
  return host.codecs.hex_decode(h)
end

-- base64 -> hex (fragments + envelopes arrive b64)
local function b64_hex(s)
  local raw = host.codecs.base64_decode(s)
  if not raw then
    return nil
  end
  return host.codecs.hex_encode(raw)
end

-- XOR two equal-length hex strings (laneKey = partB ^ mask)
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

-- ── key derivation (D2) ────────────────────────────────────────────────────

-- dT slot byte: charCode(buildId[i % len]) ^ ((i*saltMul + saltAdd) & 255)
local function dT_byte(i)
  local s = BUILD_ID
  local pos = (i % #s) + 1
  local c = string.byte(s, pos) or 0
  return c ~ ((i * SALT_MUL + SALT_ADD) % 256)
end

-- 32-byte mask from the four 8-byte fragments: slot l*8+f gets frag[l][f]
-- ^ dT(l*8+f) ^ ((l*fragMul + f*fragAdd) & 255). Golden-tested.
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

-- x-aa-boot: HMAC(HMAC(mask, bootPrefix..buildId), pT-join) hex. pT-join is the
-- Of.parts join with keyGroup mkissa and the referer host (www. stripped).
local function boot_token(mask_hex, host_name)
  local inner = host.crypto.hmac_sha256_hex(BOOT_PREFIX .. BUILD_ID, raw_of(mask_hex))
  if not inner then
    return nil, "boot hmac inner failed"
  end
  local host_clean = tostring(host_name or "mkissa.to"):gsub("^www%.", "")
  local join = table.concat({ "k9", KEY_GROUP, tostring(EPOCH), BUILD_ID, host_clean }, "/")
  return host.crypto.hmac_sha256_hex(join, raw_of(inner))
end

-- Bootstrap the lane: fetch partB, derive laneKey = partB ^ mask.
-- Re-runs when past switchAt (the server rotates keys at that instant).
local function lane()
  local now = host.now()
  if lane_cache and lane_cache.switch_at and now < lane_cache.switch_at then
    return lane_cache
  end
  local mask, err = derive_mask()
  if not mask then
    return nil, err
  end
  local boot, berr = boot_token(mask, "mkissa.to")
  if not boot then
    return nil, berr
  end
  local url = "https://api.mkissa.net/client-crypto/v1/bootstrap?buildId=" .. BUILD_ID .. "&k=k9"
  local res, ferr = host.http.fetch(url, {
    headers = {
      ["x-build-id"] = BUILD_ID,
      ["x-aa-boot"] = boot,
      ["Origin"] = "https://mkissa.to",
      ["Referer"] = "https://mkissa.to/",
    },
    accept = "application/json",
  })
  if ferr ~= nil or not res or res.status ~= 200 then
    return nil, "bootstrap status " .. tostring(ferr or (res and res.status) or 0)
  end
  local ok, body = pcall(json.decode, res.body)
  if not ok or type(body) ~= "table" or not body.partB then
    return nil, "bootstrap: no partB"
  end
  local part_hex = b64_hex(body.partB)
  if not part_hex or #part_hex ~= 64 then
    return nil, "bootstrap: partB undecodable"
  end
  local key = xor_hex(part_hex, mask)
  if not key then
    return nil, "lane key xor failed"
  end
  lane_cache = {
    lane = tostring(body.k or "k9"),
    key_hex = key,
    switch_at = tonumber(body.switchAt and math.floor(body.switchAt / 1000)) or 0,
    part_b_hex = part_hex,
  }
  return lane_cache
end

-- ── request attestation (D3) ───────────────────────────────────────────────

-- aaReq: base64(ver1 | iv12 | AES-GCM(laneKey, iv, {v:1,ts,epoch,buildId,qh,k}))
-- iv = SHA-256("epoch:buildId:qh:ts:lane")[0..12]; ts is the 5-minute slot in ms.
-- host.crypto.aes_gcm_encrypt(iv_hex, plaintext, key_hex) -> ct||tag hex.
local function aa_req(key_hex, qh)
  local ts = math.floor((host.now() or 0) / 300) * 300
  local payload = json.encode({
    v = 1,
    ts = ts * 1000, -- bundle: Math.floor(Date.now()/u0)*u0 with u0=5*60000 ms
    epoch = EPOCH,
    buildId = BUILD_ID,
    qh = qh,
    k = "k9",
  })
  local material = EPOCH .. ":" .. BUILD_ID .. ":" .. qh .. ":" .. ts .. ":k9"
  local dig = host.crypto.sha256_hex(material)
  if not dig then
    return nil, "aaReq digest failed"
  end
  local iv = dig:sub(1, 24)
  local ct_h = host.crypto.aes_gcm_encrypt(iv, payload, key_hex)
  if not ct_h then
    return nil, "aaReq encrypt failed"
  end
  return host.codecs.base64_encode(string.char(1) .. raw_of(iv) .. raw_of(ct_h))
end

-- ── AA-crypto response unwrap (D3) ─────────────────────────────────────────

-- tobeparsed: raw = ver1 | iv12 | ct | tag16. Split + decrypt to plaintext.
local function unwrap(tobeparsed, key_hex)
  local raw = host.codecs.base64_decode(tobeparsed)
  if not raw or #raw < 30 then
    return nil, "tobeparsed: too short"
  end
  if string.byte(raw, 1) ~= 1 then
    return nil, "tobeparsed: version " .. string.byte(raw, 1)
  end
  local iv_h = hex_of(raw:sub(2, 13))
  local body = raw:sub(14, #raw - 16)
  local tag_h = hex_of(raw:sub(#raw - 15))
  if not iv_h or not tag_h or #body == 0 then
    return nil, "tobeparsed: malformed envelope"
  end
  local plain = host.crypto.aes_gcm_decrypt(iv_h, hex_of(body), tag_h, key_hex)
  if not plain then
    return nil, "tobeparsed: gcm tag mismatch"
  end
  return plain
end

-- ── plain transport (search/detail) ────────────────────────────────────────

-- GET /api with variables + persisted query hash; JSON responses, no signing.
local function gql_get(qh, vars_tbl)
  local vars, everr = json.encode(vars_tbl)
  if not vars then
    return nil, everr
  end
  local extensions = json.encode({ persistedQuery = { version = 1, sha256Hash = qh } })
  local url = API .. "?variables=" .. host.url_encode(vars) .. "&extensions=" .. host.url_encode(extensions)
  local res, err = host.http.fetch(url, {
    headers = {
      ["Origin"] = "https://mkissa.to",
      ["Referer"] = "https://mkissa.to/",
      ["x-build-id"] = BUILD_ID,
    },
    accept = "application/json",
  })
  if err ~= nil or not res or res.status ~= 200 then
    return nil, "gql status " .. tostring(err or (res and res.status) or 0)
  end
  local ok, body = pcall(json.decode, res.body)
  if not ok or type(body) ~= "table" then
    return nil, "gql: malformed body"
  end
  if body.errors then
    return nil, "gql: " .. tostring(body.errors[1] and body.errors[1].message or "error")
  end
  return body.data or {}
end

return {
  API = API,
  IMG_CDN = IMG_CDN,
  BUILD_ID = BUILD_ID,
  QH_CHPAGES = QH_CHPAGES,
  QH_MANGA = QH_MANGA,
  QH_SEARCH = QH_SEARCH,
  PAGE_SIZE = PAGE_SIZE,
  b64_hex = b64_hex,
  hex_of = hex_of,
  raw_of = raw_of,
  xor_hex = xor_hex,
  derive_mask = derive_mask,
  boot_token = boot_token,
  lane = lane,
  aa_req = aa_req,
  unwrap = unwrap,
  gql_get = gql_get,
}
