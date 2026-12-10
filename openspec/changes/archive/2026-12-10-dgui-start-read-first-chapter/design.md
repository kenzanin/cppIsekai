## D1: min-by-number, not first/last row

Web takes `chapters[chapters.length - 1]` because it builds the list newest-first itself. The DGUI gets `chapters_` straight from the plugin payload, whose order is not a contract (mangafire sends newest-first, comilog/others differ, and enrichment can reorder). Min-by-number is the only order-independent answer, so it lives in a tested helper `dgui::first_chapter`.

## D2: only the no-position branch changes

A stored position still wins (`resume_ch`), so [Continue Read] semantics and the label stay as they are.