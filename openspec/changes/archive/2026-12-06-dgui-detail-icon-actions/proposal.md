# dgui-detail-icon-actions

## Why

The Detail toolbar had two problems in one session:

1. The title was printed twice — once in the view header row and again above the
   metadata card — and the header copy sat exactly where the right-aligned action
   cluster starts, so a long title pushed the buttons around.
2. Every action was a text button, so the row was wide and the Web detail
   (icon-only with tooltips) looked like a different product.

Migrate was also a top-level sidebar view while the Web UI reaches migration from
the manga detail page.

## What changes

- Detail renders the title once (metadata card only).
- Detail actions are icon-only; the full sentence lives in the hover tooltip.
- Migrate is a Detail modal opened from the toolbar; the sidebar entry is removed.

## Impact

- src/dgui/view_detail.cpp, view_detail.hpp, ui_style.hpp, main.cpp, app_state.hpp,
  tests/test_dgui.cpp.
- MigrateView stays (hosted by Detail); View::Migrate is deleted.
- Font loading prefers the Nerd Font patched Noto Sans so the glyphs render.
- No daemon endpoint changes.