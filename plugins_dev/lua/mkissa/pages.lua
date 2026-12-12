-- mkissa pages: the AA-crypto flow. Chapter id "<mangaId>/chapter-<ch>-sub"
-- splits into the chapterPages GET variables; the request carries the aaReq
-- lane attestation, the response payload arrives encrypted in data.tobeparsed.
local c = require("common")

return function(params)
  local id = params.id or ""
  local m = host.re2.find("^([^/]+)/chapter-([^/]+)-sub$", id)
  if #m < 3 then
    return { ok = false, error = "pages: unrecognised chapter id " .. id }
  end
  local manga_id, ch_string = m[2], m[3]

  local l, lerr = c.lane()
  if not l then
    return { ok = false, error = "pages: " .. tostring(lerr) }
  end
  local token, aerr = c.aa_req(l.key_hex, c.QH_CHPAGES)
  if not token then
    return { ok = false, error = "pages: " .. tostring(aerr) }
  end

  local vars = {
    mangaId = manga_id,
    translationType = "sub",
    chapterString = ch_string,
    limit = 50,
    offset = 0,
  }
  local extensions = json.encode({
    persistedQuery = { version = 1, sha256Hash = c.QH_CHPAGES },
    k = "k9",
    aaReq = token,
  })
  local url = c.API
    .. "?variables="
    .. host.url_encode(json.encode(vars))
    .. "&extensions="
    .. host.url_encode(extensions)
    .. "&k=k9"
  local res, err = host.http.fetch(url, {
    headers = {
      ["Origin"] = "https://mkissa.to",
      ["Referer"] = "https://mkissa.to/",
      ["x-build-id"] = c.BUILD_ID,
    },
    accept = "application/json",
  })
  if err ~= nil or not res or res.status ~= 200 then
    return { ok = false, error = "pages status " .. tostring(err or (res and res.status) or 0) }
  end
  local ok, body = pcall(json.decode, res.body)
  if not ok or type(body) ~= "table" then
    return { ok = false, error = "pages: malformed body" }
  end
  if body.errors then
    return { ok = false, error = "pages: " .. tostring(body.errors[1] and body.errors[1].message or "gql error") }
  end
  local parsed = (body.data or {}).tobeparsed
  if not parsed then
    return { ok = false, error = "pages: no tobeparsed payload" }
  end

  local plain, uerr = c.unwrap(parsed, l.key_hex)
  if not plain then
    return { ok = false, error = "pages: " .. tostring(uerr) }
  end
  local ok2, decoded = pcall(json.decode, plain)
  if not ok2 or type(decoded) ~= "table" or type((decoded.chapterPages or {}).edges) ~= "table" then
    return { ok = false, error = "pages: decrypted payload malformed" }
  end

  local edges = decoded.chapterPages.edges
  if #edges == 0 then
    return { ok = false, error = "pages: empty chapter" }
  end
  -- pictureUrlHead is the per-chapter CDN origin (e.g. https://ytimgf...);
  -- pictureUrls entries are the path tail in dense reading order.
  local head = tostring(edges[1].pictureUrlHead or "")
  if head == "" then
    return { ok = false, error = "pages: no pictureUrlHead" }
  end
  local out = {}
  for _, p in ipairs(edges[1].pictureUrls or {}) do
    local u = tostring(p.url or "")
    if u ~= "" then
      out[#out + 1] = head .. u
    end
  end
  if #out == 0 then
    return { ok = false, error = "pages: no picture urls" }
  end
  return { ok = true, data = out }
end
