-- Chapter-label helpers for theme engines whose sites print a relative age
-- ("6 months ago") on the SAME tag as the chapter text. SoloManga fuses them
-- with no separator ("Chapter 16 months ago": chapter 1 + 6 months read as
-- one number); MangaCatalog's hash generation glues them with newlines
-- ("Chapter 1\n 1mo ago"). split() cuts the LAST time-ago tail off the label
-- and returns both halves; release_at() turns a tail into an epoch via
-- host.now(). Number parsing stays with the host's text.chapter_num -- feed
-- it the CLEANED label or the href, never the raw fused text.
local M = {}

-- Greedy head (.*), so the captured number is the LAST run of digits before
-- "<unit> ago": "Chapter 16 months ago" splits as head "Chapter 1" + num 6,
-- and decimal labels keep their fraction ("Chapter 12.5 3 days ago"). A
-- non-match degrades to today's behaviour (tail stays in the label) instead
-- of mangling the number.
local TAIL_PAT = "^(.*)(%d+)%s*(%a+)%s+ago%s*$"

-- Collapse every whitespace run (including the newlines the hash generation
-- glues labels with -- Lua patterns' . never crosses \n) to single spaces,
-- then trim.
local function tidy(s)
  local collapsed = tostring(s):gsub("%s+", " ")
  return (collapsed:gsub("^ ", ""):gsub(" $", ""))
end

--- Split a trailing time-ago tail off a chapter label.
--- Returns label, tail (tail is "" when the label has no time-ago suffix;
--- the tail is normalized to "N unit ago", unit lowercased).
function M.split(label)
  local s = tidy(tostring(label or ""))
  local head, num, unit = s:match(TAIL_PAT)
  if not head then
    return s, ""
  end
  return tidy(head), num .. " " .. unit:lower() .. " ago"
end

local UNITS = {
  min = 60, mins = 60, minute = 60, minutes = 60,
  hr = 3600, hrs = 3600, hour = 3600, hours = 3600,
  day = 86400, days = 86400,
  wk = 604800, wks = 604800, week = 604800, weeks = 604800,
  mo = 2629746, month = 2629746, months = 2629746, -- mean tropical month
  yr = 31556952, yrs = 31556952, year = 31556952, years = 31556952,
}

--- Convert a split() tail ("6 months ago", "1mo ago") into an epoch second,
--- relative to `now` (inject host.now() so callers stay testable). Returns 0
--- for an empty tail or an unknown unit -- 0 is the ABI's "no date".
function M.release_at(tail, now)
  if not tail or tail == "" then
    return 0
  end
  local num, unit = tostring(tail):match("^(%d+)%s*(%a+)%s+ago$")
  local secs = num and UNITS[unit:lower()]
  if not secs then
    return 0
  end
  return (tonumber(now) or 0) - tonumber(num) * secs
end

--- Convenience: chapter number of the CLEANED label via the host's
--- text.chapter_num (nil when the label carries no number).
function M.number(label)
  local head = M.split(label)
  return host.text.chapter_num(head)
end

return M
