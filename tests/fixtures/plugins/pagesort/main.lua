-- Verbatim page-order block from plugins_dev/lua/atsumaru/pages.lua (lines 24-49),
-- isolated from its HTTP fetch so the sort rule is testable hermetically.
local function sort_pages(list)
  local rows = {}
  local all_numbered = true
  for i, p in ipairs(type(list) == "table" and list or {}) do
    local url = type(p) == "table" and p.image or nil
    if url ~= "" and url ~= nil then
      local n = type(p) == "table" and tonumber(p.number)
      -- Basename only: a hash name that ends in a digit must not read as a page
      -- stem, and bare file names carry no slash.
      local stem = url:match("([^/]+)$"):match("^(%d+)%.[%w]+$")
      if stem == nil then
        all_numbered = false
      end
      rows[#rows + 1] = { n = n or i, i = i, stem = tonumber(stem), url = url }
    end
  end
  table.sort(rows, function(a, b)
    local ka = all_numbered and a.stem or a.n
    local kb = all_numbered and b.stem or b.n
    if ka == kb then
      return a.i < b.i
    end
    return ka < kb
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
