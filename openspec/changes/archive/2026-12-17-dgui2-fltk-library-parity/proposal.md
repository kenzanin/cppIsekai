## Why

`dgui2/` is a bare FLTK spike (one window, a browser, a search box that does nothing). The user wants to know whether FLTK can reproduce dgui's library screen, and asked for the spike to become a real source tree at `src/dgui2` wired into xmake.

## What Changes

- Move the spike from `dgui2/` to `src/dgui2/` and make it an opt-in xmake target (`xmake build cppIsekai-dgui2`), default build stays headless.
- Rebuild the library screen on FLTK with the same layout, data and behaviour as `src/dgui`: 220px sidebar (navigation + library summary + plugin navigator + daemon footer) and a content area with the library toolbar, paged card grid and card metadata.
- Port the pure library logic that is ImGui-free already (`LibraryItem`, `LibraryFilter`, matching/sorting/paging, `LibrarySummary`) instead of inventing a second behaviour, so both UIs agree by construction.
- Load real covers from the daemon's `/cache/img` route (async curl worker, PNG/JPEG decode via libpng/libjpeg).
- Drop the popen/curl-command shortcut: the spike links `cpp-httplib` and uses it directly.

## Out of Scope

Search, detail, reader, admin/settings, logs, pinning actions, and any write operation: this change is library-screen parity only.