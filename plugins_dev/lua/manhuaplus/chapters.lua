local SITE = "https://manhuaplus.org"

function chapters(slug)
    local url = SITE .. "/manga/" .. slug .. "/ajax/chapters/"
    local html = host.http.fetch_body(url, {
        method = "POST",
        user_agent = "Mozilla/5.0 (X11; Linux x86_64) Chrome/131.0",
        headers = { Referer = SITE .. "/manga/" .. slug .. "/" }
    })
    if not html then return { data = {} } end

    local chapters = {}
    local n = 0
    for block in html:gmatch('<li.-</li>') do
        local u = block:match('href="([^"]+)"')
        local t = block:match('class="chap-name".-?>%s*(.-)%s*<') or block:match('href="[^"]+">%s*(.-)%s*</a>')
        if u then
            n = n + 1
            local num = t and tonumber(t:match("[%d.]+")) or n
            table.insert(chapters, {
                id = slug .. "~" .. n,
                number = num,
                title = t or ("Chapter " .. n),
                url = u,
                release_at = 0
            })
        end
    end
    return { data = chapters }
end
