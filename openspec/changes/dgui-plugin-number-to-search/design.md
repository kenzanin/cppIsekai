D1: the # cell becomes the click target, not the whole row. The row already carries two click actions (logo -> website, name -> Library filtered); a third whole-row target would fight them.

D2: reuse SearchView::select_plugin, a new public method that sets selected_plugin_ under the view mutex (the same lock every other write uses) and does NOT fire a search. Selecting is what the user asked for; searching needs a query.

D3: navigation is state.active_view = View::Search, set on the render thread like the existing name-click path. SearchView::render already falls back to plugins_.front() when the selected key is missing, so a disabled/unknown plugin cannot leave the page in a broken state.

D4: hover shows a hand cursor plus a tooltip naming the plugin, matching the logo/name affordances.

Rejected: a separate "Search" button column -- the row already has an Action column with Enable/Disable, and the request was for the number itself.

Rejected: passing the number as a positional argument to Search -- numbers are filtered-order indices, not stable plugin ids.