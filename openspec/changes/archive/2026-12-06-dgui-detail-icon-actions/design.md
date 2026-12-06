# dgui-detail-icon-actions — design

## D1: icon glyphs are named constants, tested by codepoint

Hard-coded escapes at each call site fail silently: a typo renders a box and nothing
breaks. Glyphs live in dgui::icons (ui_style.hpp) and one test decodes each back to a
codepoint and asserts the U+F000..U+F3FF Font Awesome range.

## D2: icon_button() reuses FramePadding so right_align stays correct

The right-aligned cluster is measured with button_run_width(), which is CalcTextSize
plus FramePadding*2 per item. icon_button uses plain ImGui::Button, the same frame
metrics, so passing the glyph constants keeps the cluster flush with the right edge.

## D3: tooltip is the label, including the disabled reason

IsItemHovered(AllowWhenDisabled) keeps tooltips working while an action is disabled,
and the tooltip carries the reason so removing inline "not in library" text loses
no information.

## D4: font fallback order

NotoSansNerdFont-Regular.ttf first (Noto Sans with the Font Awesome range merged),
then plain Noto Sans, DejaVu, Liberation. Without the patched face the UI still
starts; icons degrade to blank boxes instead of failing to boot.

## D5: MigrateView is hosted by Detail, View::Migrate is deleted

DetailView owns a MigrateView member and a migrate_open_ flag; the modal calls
migrate_view_.render(state), which already reads state.selected_manga and POSTs
/api/migrate. Deleting the enum value is the point: a sidebar entry that duplicates a
per-title action is the thing being removed. The flag is re-read after ImGui::Begin
so the window close button sticks.