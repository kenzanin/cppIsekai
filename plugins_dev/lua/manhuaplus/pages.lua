function pages(chapter_id, chapter_url)
    if not chapter_url or chapter_url == "" then return { data = {} } end
    local html = host.http.fetch_body(chapter_url, { user_agent = "Mozilla/5.0 (X11; Linux x86_64) Chrome/131.0" })
    if not html then return { data = {} } end

    local pages = {}
    for img in html:gmatch('<img[^>]+class="[^"]*wp-manga-chapter-img[^"]*"[^>]*>') do
        local u = img:match('data-src="([^"]+)"') or img:match('src="([^"]+)"')
        if u then
            u = u:gsub("^%s+", ""):gsub("%s+$", "")
            table.insert(pages, u)
        end
    end
    return { data = pages }
end
