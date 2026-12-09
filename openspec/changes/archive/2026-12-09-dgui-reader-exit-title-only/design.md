## Decisions

### D1: Gate on the done flag, not on chapter end

chapter_end(page_count, view_last) is still what arms the step into done (at_title_end), so the reader already knows when the title is finished. Reusing done keeps one source of truth and makes the pill rule a single boolean, instead of a page_count/view_last pair the caller has to get right.

The previous "done || chapter_end" predicate also meant the pill appeared at a chapter end the reader was about to leave through Next Chapter, which is exactly the case the user reported.