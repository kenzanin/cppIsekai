D1: one grid, no second section. `apply()` stops partitioning into #pinned-cards/#saved-cards; pins stay in the single list and carry data-pinned for the PIN chip. Mirror of dgui's `library_on_page` predicate.

D2: Pinned is a view toggle, not a separate fetch. `pinOnly` state (persisted in grid_prefs v3, optional ?pin=1 URL param) filters to pinned rows; the Library page keeps every row. Same row set, one predicate -- no second /api/library call.

D3: pagination covers the whole visible row set (pinned included), so a page never renders an unbounded number of covers. Pinned page reuses the same pager.

D4: keep the PIN chip as the only pinned marker on cards (dgui parity); the header/section label switches between Library and Pinned by the toggle.

D5: no server change: rows already carry `pinned`, and home_context already emits it.