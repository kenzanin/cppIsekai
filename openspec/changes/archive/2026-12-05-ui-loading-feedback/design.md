D1. One overlay, one primitive. `templates/feedback.mustache` gains #busy-overlay next to #toast-host; `window.busyOverlay(on)` is a counter (not a boolean) so overlapping htmx swaps and Alpine fetches do not turn it off early, and a 120 ms delay keeps cached hits from blinking.

D2. Why a counter and a delay. htmx fires beforeRequest/afterRequest around every swap including the grid refresh triggered by a plugin switch; two in-flight requests with a boolean flag leave the overlay stuck off or on. The 120 ms timer is shorter than a network round-trip and longer than a cache hit.

D3. Full-page loads reuse the same node. Server-rendered pages have no fetch event to hook, so the partial turns the overlay on at parse time and off on `window.load` (i.e. after cover images decode). `/read/` is excluded because the reader owns its own spinner; a full-screen overlay there would fight the pager.

D4. Detail binds to its own flag. The detail page's fetch can outlive `load`, so `templates/detail.mustache` binds the spinner to `x-show="loading"` and `static/detail.js` resets `loading` on BOTH the success and the early-return failure path (the previous early return left the spinner up forever).

D5. Reader spinner is decode-aware, paged mode only. `static/reader.js` keeps `okList` of image URLs that fired load/error and `viewReady(i)` requires every image in the current view to be in that list; `busy()` is true only in paged/spread mode. In webtoon mode images have no fixed box, so a centered spinner would sit on top of already-visible pages.

D6. Legibility over unknown page art: no opacity, solid fills, real borders. The page indicator became a black rounded-full pill with `border-zinc-500` and `text-zinc-50`; the library plugin badge went `bg-black/40` to `bg-black/75` (hover `/90`), and the same bump was applied to the status badge on the cover corner.