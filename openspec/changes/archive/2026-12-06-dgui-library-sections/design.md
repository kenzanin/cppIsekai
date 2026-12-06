## Decisions

D1. Sections: the grid splits into Pinned and Library. Pinned renders in full (the Web grid keeps pins unpaged); only the Library section is paginated.

D2. Filter/sort are pure functions in view_library.hpp (library_matches, library_less, library_sort_value, library_progress) so they are unit-testable without an ImGui context.

D3. Web parity for the 3-state badges: off -> show -> hide -> off.

D4. Web parity for ordering: active key with chosen direction, equal keys fall back to newest-added first. Dup sorts uniques last (dup_group 0 maps to -1).

D5. Page size is columns x 5 from compute_grid_metrics.

D6. The old Hide Done checkbox is removed: strict subset of the Done badge hide state. state.hide_done is deleted, not left dead.

D7. GET /api/library now emits dup_group. Additive field; existing consumers ignore it.

D8. DGUI keeps filter/sort/page in memory per session; no localStorage, no grid_prefs mirror. Restart returns to Web defaults (recent read desc).