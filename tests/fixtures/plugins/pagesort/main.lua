-- Verbatim page-order block from plugins_dev/lua/atsumaru/pages.lua (lines 24-40),
-- isolated from its HTTP fetch so the sort rule is testable hermetically.
-- p.number is authoritative: payload order is not guaranteed to be page order,
-- and page rows are stored once and served back verbatim.
local function sort_pages(list)
  local rows = {}
  for i, p in ipairs(type(list) == "table" and list or {}) do
    local url = type(p) == "table" and p.image or nil
    if url ~= "" and url ~= nil then
      local n = type(p) == "table" and tonumber(p.number)
      rows[#rows + 1] = { n = n or i, url = url }
    end
  end
  table.sort(rows, function(a, b)
    return a.n < b.n
  end)
  local out = {}
  for i, r in ipairs(rows) do
    out[i] = r.url
  end
  return out
end

function handle(req)
  if req.method == "pages" then
    return { ok = true, data = sort_pages(req.params.pages) }
  end
  return { ok = false, error = "unknown method" }
end
