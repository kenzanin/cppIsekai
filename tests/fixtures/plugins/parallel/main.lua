function handle(req)
  if req.method == "ping" then
    local res, err = host.http.fetch(req.params.url, {})
    if not res then return { ok = false, error = err or "fetch failed" } end
    return { ok = true, data = { status = res.status } }
  end
  return { ok = false, error = "unknown method" }
end
