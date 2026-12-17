## D1: one pure step helper, not a second pan path

`vertical_pan_step(pan_y, max_y, step)` clamps `pan_y - step` into the existing `clamp_pan` y range (`[-max_y, 0]`), where `max_y = max(0, draw_h - avail_h)`. Both the wheel (`step = -wheel * 60`, since wheel-down is negative and must reveal lower slices) and the arrows (`step = 0.8 * avail_h`) go through it, so there is one clamp and one sign convention (pan.y = page-top offset, negative = further down the page). The helper also reports whether it moved: when it did not (edge reached, or `max_y == 0` so the page fits), the caller turns the page. Extracting `pan_max_y(draw_h, avail_h)` keeps the draw code and the step in agreement instead of duplicating the bound.

## D2: arrows never turn the page in webtoon

Webtoon pan.y is the strip offset (`clamp_strip_pan`, not `clamp_pan`), so ArrowDown/Up just scroll the strip by 80% of the viewport, like the wheel, and the page number follows the topmost visible row. Paging there stays on Left/Right, PageUp/PageDown and Space.

## D3: Up/Down never collide with Left/Right

The existing Left/Right page turn stays exactly as is: `page_delta` gains `up`/`down` inputs that it only consults when neither was consumed by a pan (the caller passes `false` when the pan moved). In spread-v the pair stacks, so the vertical arrows pan the pair before stepping it.