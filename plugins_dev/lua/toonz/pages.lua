-- Toonz reader DOM is Cloudflare-gated: every wreq profile and plain curl get
-- "Just a moment..." on /manga/<slug>/chapter/<n>. The app-local browser walks
-- the real page and returns the in-order /uploads/chapters/ image src list.
local c = require("common")

-- Evaluated in the page; lightpanda/Chrome awaits the returned promise.
local HARVEST = [[(function(){return new Promise(function(res){var t0=Date.now();function urls(){return Array.prototype.slice.call(document.querySelectorAll('img[src^="/uploads/chapters/"]')).map(function(i){return i.getAttribute('src');}).filter(Boolean);}function done(){res(JSON.stringify(urls()));}function wait(){if(urls().length)return done();if(Date.now()-t0>8000)return done();setTimeout(wait,100);}wait();});})()]]

return function(params)
  local comic, slug, chslug = c.parse_chapter_id(params.id or params.ch_id or params.chapter)
  if not comic then
    return { ok = false, error = slug }
  end
  local url = c.SITE .. "/manga/" .. slug .. "/chapter/" .. chslug
  local _, gerr = host.browser.call("goto", { url = url, timeout_ms = 60000 })
  if gerr ~= nil then
    return { ok = false, error = "pages: goto failed: " .. tostring(gerr) }
  end
  local out, eerr = host.browser.call("evaluate", { script = HARVEST, timeout_ms = 60000 })
  if eerr ~= nil then
    return { ok = false, error = "pages: evaluate failed: " .. tostring(eerr) }
  end
  local okj, urls = pcall(json.decode, tostring(out or ""))
  if not okj or type(urls) ~= "table" then
    return { ok = false, error = "pages: bad harvest for " .. url }
  end
  local pages = {}
  for _, u in ipairs(urls) do
    if type(u) == "string" and u ~= "" then
      pages[#pages + 1] = host.url_abs(c.SITE, u)
    end
  end
  if #pages == 0 then
    return { ok = false, error = "pages: no images for " .. url }
  end
  return { ok = true, data = pages }
end
