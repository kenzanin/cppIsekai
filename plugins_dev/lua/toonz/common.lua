-- Toonz.to: Next.js manga site. JSON endpoints (/api/search, /api/suggestions,
-- /api/comics/<id>/chapters, /api/genres) answer plain wreq/curl; /manga/<slug>
-- and /manga/<slug>/chapter/<n> answer Cloudflare 403 to every wreq profile and
-- plain curl. The reader DOM (and its /uploads/chapters/ image list) is reached
-- through the app-local browser in pages.lua.
local SITE = "https://toonz.to"
local UPLOADS = SITE .. "/uploads/"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"

-- json.decode yields doubles; site ids must not reach URLs or ids as 1076911.0.
local function id_str(v)
  local n = tonumber(v)
  return n and string.format("%.0f", n) or tostring(v or "")
end

local function url_encode(s)
  return tostring(s or ""):gsub("[^%w%.%-~_]", function(c)
    return string.format("%%%02X", c:byte())
  end)
end

-- GET /api/... -> decoded JSON table, or nil,err.
local function get_json(path)
  local res, err = host.http.fetch(SITE .. path, {
    headers = { ["User-Agent"] = UA, ["Accept"] = "application/json" },
  })
  if err ~= nil or not res or res.status ~= 200 then
    return nil, "api status " .. tostring(err or (res and res.status) or 0)
  end
  local ok, doc = pcall(json.decode, res.body)
  if not ok or type(doc) ~= "table" then
    return nil, "api: bad json"
  end
  return doc, nil
end

-- The reader renders only one (paged) or the first few (vertical) images, but
-- the Next.js RSC payload inside the HTML carries every chapter image filename.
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
  -- ponytail: numeric stems are toonz's sortOrder; hash-named releases keep the
  -- payload order. Extend with a real sortOrder parse if the site ever emits one.
  if numeric then
    table.sort(out, function(a, b)
      return tonumber(a:match("/(%d+)%.%a+$")) < tonumber(b:match("/(%d+)%.%a+$"))
    end)
  end
  return out
end

-- API cover paths are relative to /uploads/ (`covers/<slug>_thumb.webp`).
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

-- Suggestions carry metadata but no slug; resolve it from the tiny title search
-- (exact id match), falling back to a slugified title for direct-id deep links.
local function slugify(title)
  local s = tostring(title or ""):lower():gsub("[^%w]+", "-"):gsub("^%-+", ""):gsub("%-+$", "")
  return s ~= "" and s or "manga"
end

local function slug_of(id, title)
  local doc = get_json("/api/search?q=" .. url_encode(title or ""))
  if doc then
    for _, r in ipairs(doc.results or {}) do
      if tostring(r.id) == tostring(id) and type(r.slug) == "string" and r.slug ~= "" then
        return r.slug
      end
    end
  end
  return slugify(title)
end

local function series_slug(id)
  local doc = get_json("/api/suggestions?comicId=" .. url_encode(id))
  if not doc then
    return slugify(id)
  end
  return slug_of(id, doc.title)
end

-- Chapter id carries everything pages.lua needs: comicId:seriesSlug:chapterSlug.
local function chapter_id(comic, slug, chslug)
  return id_str(comic) .. ":" .. tostring(slug) .. ":" .. tostring(chslug)
end

local function parse_chapter_id(s)
  local comic, slug, chslug = tostring(s or ""):match("^([^:]+):([^:]+):([^:]+)$")
  if not comic or comic == "" or slug == "" or chslug == "" then
    return nil, "toonz: bad chapter id " .. tostring(s)
  end
  return comic, slug, chslug
end

return {
  SITE = SITE,
  UA = UA,
  id_str = id_str,
  url_encode = url_encode,
  get_json = get_json,
  cover_of = cover_of,
  genre_names = genre_names,
  slugify = slugify,
  slug_of = slug_of,
  series_slug = series_slug,
  chapter_id = chapter_id,
  parse_chapter_id = parse_chapter_id,
  page_paths = page_paths,
}
