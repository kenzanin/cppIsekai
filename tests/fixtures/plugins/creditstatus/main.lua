-- Verbatim credit_status block from plugins_dev/lua/mangamikan/main.lua, isolated
-- from its HTTP fetch so the status rule is testable hermetically. The site
-- moved status out of a <dt>/<span> field into the credit line
-- ("Ongoing · 18+ · By Author"), where the age gate and byline are not status.
local function strip(s)
  return host.text.strip_html(tostring(s or "")):gsub("^%s+", ""):gsub("%s+$", "")
end

local function credit_status(body)
  local credit = body:match('<p class="book__credit">(.-)</p>')
  if not credit then
    return nil
  end
  for seg in strip(credit):gmatch("[^·]+") do
    local s = seg:gsub("^%s+", ""):gsub("%s+$", "")
    local n = host.text.normalize_status(s)
    if n ~= "unknown" then
      return s
    end
  end
  return nil
end

function handle(req)
  if req.method == "credit_status" then
    return { ok = true, data = { status = credit_status(req.params.html or "") } }
  end
  return { ok = false, error = "unknown method" }
end
