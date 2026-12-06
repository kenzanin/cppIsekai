# Web ↔ desktop reader parity

| Web control / behaviour | Desktop control | Source |
|---|---|---|
| Reading mode select (paged, spread) | Mode combo in the reader top bar | `ReadMode`, `mode_string` |
| Zoom out, preset, in | `-`, `Fit W / Fit H / 1:1 / Custom %`, `+` | `zoom_token`, `fit_scale` |
| Direction ltr/rtl | Direction combo; arrows and tap zones mirror | `Direction`, `page_third` |
| `n / m` page label | Page label in the top bar | `page`, `page_count` |
| Chapter dropdown | `##chapter` combo; jumps to any chapter | `/api/chapters` |
| Exit to detail | `< Back to Detail` and Escape | `selected_manga` |
| Page grid (≤24 pages) / dropdown (>24) | Bottom bar grid or combo | `uses_page_grid` |
| Tap zones and centre chrome toggle | Pointer thirds and hidden-chrome pill | `page_third` |
| Keyboard map | Space / Shift+Space, PageUp/Down, Home/End, +/-/0, Escape | `key_page_target` |
| Shared reading position | `POST /reader/position` writes mode/direction/zoom; `GET /api/position` restores them | `ReaderPrefs` |
| Library cards open Detail | Cover and title clicks open Detail; Pin lives in Detail | `View::Detail` |

Unsupported modes are not offered: the OpenGL renderer draws paged and spread only.
