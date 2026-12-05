## Context

The web UI is Crow templates + htmx; the desktop GUI must not link the daemon's
store/plugin internals (REQ-DGUI-01), so every view is a thin client of the same
JSON endpoints the browser uses (REQ-DGUI-02).

## Decisions

### D1: HTTP client with a shared endpoint

`HttpClient` copies share one `shared_ptr<Endpoint>{mutex, url}`, so
`TextureCache` (which takes a client by value) keeps allowing copies while a
Settings retarget stays visible to the cache workers. A plain mutex member would
delete the copy constructor and break `image_loader`.

### D2: One blocked loop, woken by events

`glfwWaitEvents()` idles the UI; every background completion (image upload,
view task) calls `glfwPostEmptyEvent()`. A view switch performed inside a frame
leaves the rest of that frame drawing the old view, so the loop compares
`active_view` before and after and posts one extra frame.

### D3: Reader pages come from /api/pages only

The response already carries `pages` plus `prev_ch/prev_ch_id` and
`next_ch/next_ch_id`, so chapter switching needs no chapter-list call. Pages
arrive as host-rendered `/cache/img` paths: the client never builds cache paths
(ratio suffixes and v3 rel_path stay host-owned).

### D4: Position sync without a timer

The reader POSTs `/reader/position` as soon as no save is in flight, and
overwrites `pending_page_` while one is. A wall-clock debounce would need a
timer to wake the idle loop; without one, a fully cached chapter would never
persist its position because no image event arrives.

### D5: Deferred admin flows

Enrichment (multi-source candidate wizard) and migrate are left to
`desktop-dgui-admin-extras`: they are separate flows with their own API
surface, and including them here would block library/search/detail/reader work.
