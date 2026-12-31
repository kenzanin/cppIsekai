-- GD Scans (gdscans.com): WordPress Madara theme, HTML scraping.
-- Port of goIsekai examples/plugins/lua/anisascans pattern; adapted to cppIsekai host tools.
-- Envelope { ok, data | error }; canonical manga fields per the mangadex plugin.
local BASE = "https://gdscans.com"

local trim = host.text.trim
local unescape = host.text.unescape
local strip_html = host.text.strip_html
local normalize_status = host.text.normalize_status

local http_req = host.http.fetch_body

local function chapter_num(s)
  return host.text.chapter_num(tostring(s or "")) or 0
end

local function find_all(s, pattern)
  return host.re2.find_all(pattern, tostring(s or ""))
end

local function find1(s, pattern)
  return host.re2.capture(pattern, tostring(s or ""))
end

return {
  BASE = BASE,
  trim = trim,
  unescape = unescape,
  strip_html = strip_html,
  normalize_status = normalize_status,
  http_req = http_req,
  chapter_num = chapter_num,
  find_all = find_all,
  find1 = find1,
}
