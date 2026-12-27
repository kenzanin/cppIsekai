-- Webnex (webnex.cc): Next.js app-router site, fully server-rendered HTML and
-- no Cloudflare (cf_clearance is minted by the browser on first visit). The RSC
-- flight payload in <script> repeats the same text but with every quote escaped,
-- so the class="..."-shaped regexes below can only match the DOM. Chapters are
-- paged 50 at a time on the detail page (?page=N#chapters), one row per group
-- upload (same number, different group) -> dedupe by number.
--
-- Page images come from /read/<manga>-<chapter>/pages, which only returns
-- real URLs after the chapter is "opened" via a Next.js Server Action POST:
--   POST /read/<cid>  header: next-action: <40-char hex>
--   body: ["<uploadId>", "<group>", false]   (open the chapter)
--   body: ["<uploadId>", "<group>"]          (confirm, returns chapter list)
-- The two next-action IDs are stable server action references (observed across
-- multiple chapters and redeploys in the HAR). The POST must run inside the
-- browser session (has cf_clearance + wnx_reader_v3 cookies), so pages() uses
-- host.browser.call("goto" + "evaluate") with synchronous XHR.
--
-- Content rating filter: browse supports ?rating=<level> with levels
-- safe / suggestive / erotica / pornographic (from SeriesRatingsProvider).
-- Envelope { ok, data | error }.
local SITE = "https://webnex.cc"
local UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36"
local SITE_PAGE = 36 -- cover-grid cards per browse page
local MAXPAGES = 40   -- ponytail: 2000 chapters; raise if a series outgrows it

-- Next.js Server Action IDs for /read/<cid> (observed stable in HAR captures).
local NEXT_ACTION_OPEN    = "70699248731563328c16d20debdc70300f42dfae4e"
local NEXT_ACTION_CONFIRM = "60f517b833fca7f3c409773fd682afd0028dc4dee5"

-- Content rating levels supported by webnex browse filter.
local RATING_LEVELS = { safe = true, suggestive = true, erotica = true, pornographic = true }

local function find1(s, pattern)
  return host.re2.capture(pattern, tostring(s or ""))
end

local function strip(s)
  return (host.text.strip_html(tostring(s or "")):gsub("%s+", " "))
end

local function abs(u)
  return host.url_abs(SITE, tostring(u or ""))
end

local function html(url)
  local res, err = host.http.fetch(url, { user_agent = UA, timeout_ms = 30000 })
  if err ~= nil or not res then
    return nil, "webnex: fetch failed: " .. tostring(err)
  end
  if res.status ~= 200 then
    return nil, "webnex: upstream status " .. tostring(res.status)
  end
  return res.body
end

-- One cover-grid card: <li class="card-item"> ... /manga/<slug> ... <h3> name
local function cards(body)
  local items = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li class="card-item">(.*?)</li>]], body)) do
    local block = m[2]
    local slug = find1(block, [[href="/manga/([^"?#]+)]])
    if slug then
      local name = strip(find1(block, [[(?s)<h3 class="card-title">(.*?)</h3>]]))
      items[#items + 1] = {
        id = slug,
        slug = slug,
        name = (name ~= "" and name or slug),
        cover = abs(find1(block, [[<img src="([^"]+)"]])),
        url = SITE .. "/manga/" .. slug,
      }
    end
  end
  return items
end

-- Host page window -> the site pages that cover it, plus the offset into the
-- first one.
local function window_of(page, limit)
  local first = (page - 1) * limit + 1
  local last = page * limit
  return first, last, math.ceil(first / SITE_PAGE), math.ceil(last / SITE_PAGE)
end

local function slice_of(items, start, limit)
  local out = {}
  for i = start, math.min(start + limit - 1, #items) do
    if items[i] ~= nil then
      out[#out + 1] = items[i]
    end
  end
  return out
end

local function search(p)
  local q = strip(p.q or p.query or p.title or p.name or "")
  local rating = tostring(p.rating or "")
  if rating ~= "" and not RATING_LEVELS[rating] then
    rating = ""
  end
  local page = math.max(1, tonumber(p.page) or 1)
  local limit = math.max(1, tonumber(p.limit) or SITE_PAGE)
  -- The host asks for a (page, limit) slice while the site pages by 36, so the
  -- covering site pages are fetched and sliced here (keroscans/1manga pattern).
  local first, _, sp1, sp2 = window_of(page, limit)
  local out, seen, total = {}, {}, nil
  for sp = sp1, sp2 do
    local url = SITE .. "/browse?page=" .. string.format("%d", sp)
    if q ~= "" then
      url = url .. "&q=" .. host.url_encode(q)
    end
    if rating ~= "" then
      url = url .. "&rating=" .. rating
    end
    local body, err = html(url)
    if not body then
      if sp == sp1 and sp1 > 1 then
        break -- past the last site page: the tail is empty, not an error
      end
      return { ok = false, error = err }
    end
    total = total or tonumber(find1(body, [[class="results-count"><strong>([0-9]+)</strong>]]))
    for _, item in ipairs(cards(body)) do
      if not seen[item.id] then
        seen[item.id] = true
        out[#out + 1] = item
      end
    end
    if #out == 0 and sp == sp1 then
      break
    end
  end
  local items = slice_of(out, first - (sp1 - 1) * SITE_PAGE, limit)
  total = total or #out
  return { ok = true, data = { items = items, total = total, pages = math.ceil(total / limit) } }
end

-- Series facts live in the badge row ("Ongoing", "Manga", "2023", ...):
-- normalize_status passes unknown words through, so the status is the first
-- badge that lands on the canonical vocabulary.
local STATUS = { Ongoing = true, Completed = true, Hiatus = true, Dropped = true, Upcoming = true }

local function badge_facts(badges)
  local status, year = "", 0
  for _, m in ipairs(host.re2.find_all([[(?s)<li[^>]*>(.*?)</li>]], badges)) do
    local norm = host.text.normalize_status(strip(m[2]))
    if status == "" and STATUS[norm] then
      status = norm
    end
  end
  year = tonumber(find1(badges, [[from=([0-9]{4})]])) or 0
  return status, year
end

local function detail(p)
  local slug = tostring(p.id or p.slug or "")
  if slug == "" then
    return { ok = false, error = "webnex: missing id" }
  end
  local body, err = html(SITE .. "/manga/" .. slug)
  if not body then
    return { ok = false, error = err }
  end
  local status, year = badge_facts(find1(body, [[(?s)<ul class="series-badges"[^>]*>(.*?)</ul>]]) or "")
  local tags = {}
  local genre_row = find1(body, [[(?s)<dt class="detail-label">Genres</dt><dd>(.*?)</dd>]]) or ""
  for _, m in ipairs(host.re2.find_all([[<a class="chip"[^>]*>([^<]+)</a>]], genre_row)) do
    local t = strip(m[2])
    if t ~= "" then
      tags[#tags + 1] = t
    end
  end
  return { ok = true, data = {
    id = slug,
    name = strip(find1(body, [[(?s)<h1[^>]*>(.*?)</h1>]])),
    cover = abs(find1(body, [[<img src="([^"]+)" alt="[^"]*cover" class="cover-img"]])),
    description = strip(find1(body, [[(?s)<div class="series-desc">(.*?)</div>]])),
    status = status,
    tags = tags,
    release_at = year > 0 and (tonumber(host.text.date_epoch(year .. "-01-01")) or 0) or 0,
    url = SITE .. "/manga/" .. slug,
  } }
end

local function ch_rows(body)
  local out = {}
  for _, m in ipairs(host.re2.find_all([[(?s)<li class="ch-row">(.*?)</li>]], body)) do
    local block = m[2]
    local href = find1(block, [[href="/read/([^"?]+)]])
    if href then
      local label = strip(find1(block, [[visually-hidden">Chapter </span>([^<]+)]]))
      out[#out + 1] = {
        id = href,
        number = tonumber(label) or 0,
        label = label,
        release_at = tonumber(host.text.date_epoch(tostring(find1(block, [[dateTime="([^"]+)"]])))) or 0,
        url = SITE .. "/read/" .. href,
      }
    end
  end
  return out
end

-- Same chapter number arrives once per uploading group (site shows the
-- newest/best row first, so the first row for a number wins).
local function dedupe(rows)
  local out, seen = {}, {}
  for _, c in ipairs(rows) do
    local key = c.number > 0 and tostring(c.number) or c.id
    if not seen[key] then
      seen[key] = true
      local label = c.label or ""
      out[#out + 1] = {
        id = c.id,
        number = c.number,
        title = (label ~= "" and ("Chapter " .. label) or "Chapter"),
        release_at = c.release_at,
        url = c.url,
      }
    end
  end
  table.sort(out, function(a, b) return a.number < b.number end)
  return out
end

local function chapters(p)
  local slug = tostring(p.id or p.slug or "")
  if slug == "" then
    return { ok = false, error = "webnex: missing id" }
  end
  local base = SITE .. "/manga/" .. slug
  local body, err = html(base)
  if not body then
    return { ok = false, error = err }
  end
  local last = 1
  for _, m in ipairs(host.re2.find_all([[page=([0-9]+)#chapters]], body)) do
    last = math.max(last, tonumber(m[2]) or 1)
  end
  local rows = ch_rows(body)
  for page = 2, math.min(last, MAXPAGES) do
    local more = html(base .. "?page=" .. string.format("%d", page) .. "#chapters")
    if not more then
      break
    end
    for _, r in ipairs(ch_rows(more)) do
      rows[#rows + 1] = r
    end
  end
  return { ok = true, data = dedupe(rows) }
end

-- Pages: open the chapter in the browser (Next.js Server Action), then read
-- image URLs from the rendered DOM. The /read/<cid>/pages endpoint returns
-- encrypted RSC payload, so images are extracted from <img> tags after the
-- page renders them client-side.
local function pages(p)
  local cid = tostring(p.id or p.ch_id or p.chapter or "")
  if not cid:match("^[%w%-_]+$") then
    return { ok = false, error = "webnex: missing or bad chapter id" }
  end

  -- Step 1: load the reader page so the browser session has cf_clearance + wnx_reader_v3
  if not host.browser.call("goto", { url = SITE .. "/read/" .. cid }) then
    return { ok = false, error = "webnex: browser goto failed for " .. cid }
  end

  -- Step 2: wait for the page to hydrate (reader container present)
  if not host.browser.call("wait", { expression = "document.querySelector('.reader') || document.querySelector('img') || !!window.__NEXT_DATA__", timeout_ms = 15000 }) then
    -- Not fatal: continue to the POST step anyway
  end

  -- Step 3: open the chapter via Next.js Server Action POST (inside browser session)
  local script = string.format([[
    (function() {
      var html = document.documentElement.innerHTML;
      var m = html.match(/chapter-[A-Za-z0-9_-]+/);
      var uploadId = m ? m[0] : null;
      if (!uploadId) return JSON.stringify({pages: [], msg: 'no upload id found'});
      var gm = html.match(/"group":"([^"]+)"/) || html.match(/"uploader":"([^"]+)"/);
      var group = gm ? gm[1] : "";

      function post(action, body) {
        var xhr = new XMLHttpRequest();
        xhr.open('POST', '/read/%s', false);
        xhr.setRequestHeader('next-action', action);
        xhr.setRequestHeader('accept', 'text/x-component');
        xhr.setRequestHeader('content-type', 'text/plain;charset=UTF-8');
        xhr.send(JSON.stringify(body));
        return xhr.responseText;
      }

      var r1 = post('%s', [uploadId, group, false]);
      var r2 = post('%s', [uploadId, group]);
      return JSON.stringify({ok: true, r1: String(r1).slice(0,100), r2: String(r2).slice(0,100)});
    })()
  ]], cid, NEXT_ACTION_OPEN, NEXT_ACTION_CONFIRM, cid)

  local result = host.browser.call("evaluate", { script = script })
  if not result or result == "" then
    return { ok = false, error = "webnex: browser evaluate returned empty for " .. cid }
  end

  local okj, doc = pcall(json.decode, result)
  if not okj or type(doc) ~= "table" or not doc.ok then
    return { ok = false, error = "webnex: server action failed for " .. cid .. ": " .. tostring(result) }
  end

  -- Step 4: wait for images to render, then extract src attributes
  if not host.browser.call("wait", { expression = "document.querySelectorAll('img[src]').length > 0", timeout_ms = 10000 }) then
    return { ok = false, error = "webnex: no images rendered for " .. cid }
  end

  local extract = string.format([[
    (function() {
      var imgs = document.querySelectorAll('img[src]');
      var out = [];
      for (var i = 0; i < imgs.length; i++) {
        var src = imgs[i].src;
        if (src && src.startsWith('http')) out.push(src);
      }
      return JSON.stringify({pages: out});
    })()
  ]])

  result = host.browser.call("evaluate", { script = extract })
  if not result or result == "" then
    return { ok = false, error = "webnex: image extract failed for " .. cid }
  end

  okj, doc = pcall(json.decode, result)
  if not okj or type(doc) ~= "table" or type(doc.pages) ~= "table" then
    return { ok = false, error = "webnex: invalid image JSON for " .. cid .. ": " .. tostring(result) }
  end

  local out = {}
  for _, u in ipairs(doc.pages) do
    if type(u) == "string" and u ~= "" then
      out[#out + 1] = u
    end
  end
  if #out == 0 then
    return { ok = false, error = "webnex: no page images found in DOM for " .. cid }
  end
  return { ok = true, data = out }
end

local M = {
  search = search,
  detail = detail,
  chapters = chapters,
  pages = pages,
  -- Test-only helpers: parse HTML directly, no network.
  cards = function(p) return { ok = true, data = cards(p.html or p.text or "") } end,
  badge_facts = function(p)
    local status, year = badge_facts(p.html or p.text or "")
    return { ok = true, data = { status = status, year = year } }
  end,
  chapters_of = function(p) return { ok = true, data = ch_rows(p.html or p.text or "") } end,
}
function handle(req)
  local fn = M[req.method]
  if not fn then
    return { ok = false, error = "webnex: unknown method " .. tostring(req.method) }
  end
  return fn(req.params or {})
end