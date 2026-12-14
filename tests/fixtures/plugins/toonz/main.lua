-- Verbatim pure helpers from plugins_dev/lua/toonz/common.lua, isolated from
-- the HTTP and browser calls. The task: covers are /uploads/-relative, chapter
-- ids carry comic:series:chapter slugs for the Cloudflare-gated reader, and
-- genres are plain strings.
local SITE = "https://toonz.to"
local UPLOADS = SITE .. "/uploads/"

local function cover_of(path)
  local p = tostring(path or "")
  if p == "" then
    return ""
  end
  if p:match("^https?://") then
    return p
  end
  p = p:gsub("^/", "")
  if p:match("^uploads/") then
    return SITE .. "/" .. p
  end
  return UPLOADS .. p
end

local function genre_names(doc)
  local out = {}
  for _, g in ipairs(type(doc) == "table" and (doc.genres or doc) or {}) do
    local name = type(g) == "table" and (g.name or g.title) or g
    if type(name) == "string" and name ~= "" then
      out[#out + 1] = name
    end
  end
  return out
end

local function slugify(title)
  local s = tostring(title or ""):lower():gsub("[^%w]+", "-"):gsub("^%-+", ""):gsub("%-+$", "")
  return s ~= "" and s or "manga"
end

local function chapter_id(comic, slug, chslug)
  local n = tonumber(comic)
  local id = n and string.format("%.0f", n) or tostring(comic)
  return id .. ":" .. tostring(slug) .. ":" .. tostring(chslug)
end

local function parse_chapter_id(s)
  local comic, slug, chslug = tostring(s or ""):match("^([^:]+):([^:]+):([^:]+)$")
  if not comic or comic == "" or slug == "" or chslug == "" then
    return nil, "toonz: bad chapter id " .. tostring(s)
  end
  return comic, slug, chslug
end

local function page_paths(html)
  local out, seen, numeric = {}, {}, true
  for path in tostring(html or ""):gmatch("chapters/%d+/%d+/%w[%w._-]*%.%a+") do
    if not seen[path] then
      seen[path] = true
      if not path:match("/%d+%.%a+$") then
        numeric = false
      end
      out[#out + 1] = path
    end
  end
  if numeric then
    table.sort(out, function(a, b)
      return tonumber(a:match("/(%d+)%.%a+$")) < tonumber(b:match("/(%d+)%.%a+$"))
    end)
  end
  return out
end

function handle(req)
  if req.method == "cover_of" then
    return { ok = true, data = { cover = cover_of(req.params.path) } }
  end
  if req.method == "genre_names" then
    return { ok = true, data = { names = genre_names(req.params.doc) } }
  end
  if req.method == "slugify" then
    return { ok = true, data = { slug = slugify(req.params.title) } }
  end
  if req.method == "chapter_id" then
    return { ok = true, data = { id = chapter_id(req.params.comic, req.params.slug, req.params.chslug) } }
  end
  if req.method == "parse_chapter_id" then
    local comic, slug, chslug = parse_chapter_id(req.params.id)
    local out = { comic = comic, chslug = chslug }
    if comic then
      out.slug = slug
    else
      out.error = slug
    end
    return { ok = true, data = out }
  end
  if req.method == "page_paths" then
    return { ok = true, data = { paths = page_paths(req.params.html) } }
  end
  return { ok = false, error = "unknown method" }
end
