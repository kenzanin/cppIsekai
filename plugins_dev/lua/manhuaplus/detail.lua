local SITE = "https://manhuaplus.org"

function detail(slug)
    local url = SITE .. "/manga/" .. slug .. "/"
    local html = host.http.fetch_body(url, { user_agent = "Mozilla/5.0 (X11; Linux x86_64) Chrome/131.0", headers = { Referer = SITE .. "/" } })
    if not html then return { error = "fetch failed" } end

    local name = html:getattr(html, "property=\"og:title\"", "content") or ""
    local cover = html:getattr(html, "property=\"og:image\"", "content") or ""
    local desc = html:match('<div class="description-summary".-?>.-<p>(.-)</p>') or ""
    desc = desc:gsub("<[^<>]+>", "")

    return {
        id = slug,
        name = name,
        cover = cover,
        description = desc,
        status = "Ongoing",
        authors = {},
        artists = {},
        tags = {}
    }
end
