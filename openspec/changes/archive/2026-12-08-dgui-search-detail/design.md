## D1 — origin memory lives in AppState

`AppState::detail_origin` (default Library) is set by `open_detail(plugin, id, title, View origin = View::Library)`. The reader keeps the same `selected_manga`, so Detail -> Reader -> Detail never rewrites the origin. A reader opened straight from the library grid re-establishes the selection with the default Library origin, which is where that flow came from anyway.

## D2 — Add to Library posts the same body SearchView posts

`POST /api/library` with `{plugin, slug, name, cover}` — the exact envelope `SearchView::save_manga` sends. Success flips `in_library_`, marks the library grid dirty and reports through the status line. No reload: the chapters and the detail payload were already fetched for an unsaved title.

## D3 — one control slot, not two dead ones

Migrate, Remove, Pin, Dim and Enrich all require a saved row. When the title is not saved the top bar therefore shows a single accent plus (Add to Library) in place of the `| Remove` pair, instead of rendering disabled icons whose tooltips all say "save to library to ...".

## D4 — back label is derived, not stored

`detail_back_label(View)` is a pure helper so the label and the target cannot drift apart; the target is simply `state.detail_origin`.