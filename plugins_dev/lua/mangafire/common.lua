-- MangaFire plugin (mangafire.to): v2 JSON API signed by the site's own
-- polyfill. The token is `prefix.period.HMAC` where period is the 10-minute
-- epoch in base36 and HMAC covers "period\npath?query" -- keyed by material
-- the site derives at runtime, so the keys cannot be hardcoded (they rotate
-- with each daily rebuild). Instead of reimplementing that derivation we let
-- the real page do it: navigate once, then import the loaded polyfill module
-- and call its own sign (export a) and decrypt (export r) functions.
-- Envelope { ok, data | error }; canonical manga fields per the mangadex plugin.
local API_URL = "https://mangafire.to"
local REFERER = "https://mangafire.to/"

-- One browser round-trip for an arbitrary signed API call. `target` is the
-- path+query the signature covers (the vrf param is appended by the signer);
-- `decode` controls whether the body is handed to the polyfill's decryptor
-- (x-enc: 1 responses) or returned as plain text.
local function browser_call(target, decode)
  local script = string.format([[
(async () => {
  const polyUrl = performance.getEntriesByType('resource').map(e => e.name).filter(u => /polyfill-.*\.js/.test(u))[0];
  if (!polyUrl) return JSON.stringify({ err: 'polyfill not loaded' });
  const poly = await import(polyUrl);
  const signRequest = poly.a, readProtectedBody = poly.r;
  const signed = await signRequest({ url: %q, headers: {} }, (cfg) => location.origin + cfg.url);
  const resp = await fetch(signed.url, { credentials: 'include', headers: { Accept: 'application/json' } });
  const buf = new Uint8Array(await resp.arrayBuffer());
  if (resp.headers.get('x-enc') === '1' && %s) {
    // the decryptor reads headers as a plain object: h['x-enc'] and h.get(k)
    const hdrs = { 'x-enc': resp.headers.get('x-enc') || undefined, get: (k) => resp.headers.get(k) };
    const dec = await readProtectedBody({ data: buf.buffer, headers: hdrs, status: resp.status, config: signed, request: {} });
    return JSON.stringify({ status: resp.status, body: dec.data ?? dec });
  }
  return JSON.stringify({ status: resp.status, text: new TextDecoder().decode(buf) });
})()
]], target, decode and "true" or "false")
  local out, err = host.browser.call("evaluate", { script = script })
  if err ~= nil then
    return nil, err
  end
  local env = json.decode(out) or {}
  if env.err ~= nil then
    return nil, "mangafire: " .. tostring(env.err)
  end
  if env.body ~= nil then
    return env.body, nil
  end
  local text = env.text or ""
  if env.status ~= nil and env.status ~= 200 then
    return nil, "upstream status " .. tostring(env.status) .. ": " .. text:sub(1, 80)
  end
  local ok, data = pcall(json.decode, text)
  if not ok then
    return nil, "mangafire: invalid JSON"
  end
  return data, nil
end

-- Navigate the shared browser tab to mangafire (idempotent per process).
local navigated = false
local function ensure_page()
  if navigated then
    return true, nil
  end
  local _, err = host.browser.call("goto", { url = API_URL .. "/" })
  if err ~= nil then
    return false, err
  end
  navigated = true
  return true, nil
end

local function api_get(path, params)
  local ok, nerr = ensure_page()
  if not ok then
    return nil, nerr
  end
  local parts = {}
  for k, v in pairs(params or {}) do
    parts[#parts + 1] = k .. "=" .. host.url_encode(tostring(v))
  end
  table.sort(parts)
  local target = path
  if #parts > 0 then
    target = path .. "?" .. table.concat(parts, "&")
  end
  return browser_call(target, true)
end

local function sanitize_title(s)
  return (host.text.strip_html(tostring(s or "")):gsub("%s+", " "))
end

local strip_html = sanitize_title

local normalize_status = host.text.normalize_status

local GENRE_IDS = require("genres").map

local function cover_of(poster)
  if type(poster) == "table" then
    return poster.medium or poster.large or poster.small or ""
  end
  return tostring(poster or "")
end

return {
  API_URL = API_URL,
  REFERER = REFERER,
  api_get = api_get,
  ensure_page = ensure_page,
  browser_call = browser_call,
  sanitize_title = sanitize_title,
  strip_html = strip_html,
  normalize_status = normalize_status,
  GENRE_IDS = GENRE_IDS,
  cover_of = cover_of,
}
