## D1: dedupe inside window_parts, not in the chapter list

The duplicate releases are real rows with real page lists (different CDN urls, same content). Dropping them at store level would break per-release reading and CBZ export. The window is the only consumer that must not treat them as successive chapters, so the fix is one guard in the walk: remember the number that last contributed (seeded with the position chapter's number) and skip any later chapter with that same number.

## D2: the guard is order-agnostic

window_parts already stable-sorts by (number, id), so "later releases of the same number" is exactly "adjacent entries with an equal number". Seeding the guard with the anchor's number also covers the case where the anchor is the id-max release: the id-min sibling sorts before it and is never visited anyway.

## D3: DGUI column order is data, not scattered indices

The render code hardcodes eight TableSetupColumn calls and eight TableSetColumnIndex numbers, so moving a column means editing nine places. A small constexpr table (label + width) in view_detail.hpp makes the order declarative and testable, and the cell indices become named constants.

## D4: no ABI, no store, no web change

The web reader builds its own chapter list and already renders skip next to the row; the plugin ABI is untouched.