-- Text helpers shared by the 1manga scrapers (React comment decoding, tag/status
-- canonical forms). Pure functions; imported with require("text").
local M = {}

-- React leaves <!-- --> between interpolated fragments; drop them so the
-- remaining text can be matched with plain Lua patterns.
function M.decomment(s)
  return (tostring(s or ""):gsub("<!%-%-.-%-%->", ""))
end

function M.unesc(s)
  return host.text.clean(s) -- trim + entity decode fixpoint, host-owned
end

function M.strip_tags(s)
  return host.text.strip_html(s) -- tags + entities + trim, host-owned
end

-- "12-08-2025" (M-D-Y, the site's chapter date) -> "2025-12-08".
function M.iso_date(raw)
  local mo, d, y = string.match(tostring(raw or ""), "^(%d%d?)-(%d%d?)-(%d%d%d%d)$")
  if not mo then
    return ""
  end
  return string.format("%04d-%02d-%02d", tonumber(y), tonumber(mo), tonumber(d))
end

-- Plugin-local normalizers (Go-port style). The host stays the source of
-- truth; we feed it already-canonical values: status is lowercase canonical,
-- tags are lowercase trimmed/collapsed/deduped. Same shape the store folds.
function M.normalize_status(s)
  return host.text.normalize_status(s)
end

function M.normalize_tag(s)
  s = tostring(s or "")
  s = s:gsub("[_%s]+", " ")
  s = s:gsub("^%s+", ""):gsub("%s+$", "")
  return s:lower()
end

-- Site chapter labels include scrape noise: "CHapter 3860" and "3854-eng-li".
-- Drop those (the host renders the number itself); keep real titles verbatim.
function M.clean_title(s)
  if s == "" then
    return ""
  end
  if string.match(s, "^%a+apter%s*[%d%.]+$") then
    return ""
  end
  if string.match(s, "^[%d%.]+%-%a+%-%a+$") then
    return ""
  end
  return s
end

-- longest <p> body on the page that carries prose (detail synopsis); the genre
-- row is a <p> of anchors and loses on length plus the <a> test.
function M.longest_paragraph(html)
  local best = ""
  for body in string.gmatch(html or "", "<p[^>]->(.-)</p>") do
    if not body:find("<a ", 1, true) then
      local text = M.strip_tags(body)
      if #text > #best then
        best = text
      end
    end
  end
  return (#best >= 60) and best or ""
end

return M
