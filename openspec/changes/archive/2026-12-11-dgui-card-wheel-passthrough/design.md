## D1: Flag the card child, not the grid

The card is a layout container, never a scroll surface. ImGuiWindowFlags_NoScrollbar alone hides the scrollbar but leaves the window scrollable by wheel; ImGuiWindowFlags_NoScrollWithMouse is the flag that makes FindBestWheelingWindow walk past a child to its parent (imgui.cpp, UpdateMouseWheel bubbling loop). Both flags together are what the card needs.

Rejected: sizing card_h to the exact content height. It fixes today's pixel overflow but any future chip row, DPI scale or font change re-introduces the lock, and the card still silently scrolls by keyboard.

## D2: One constant shared by both grids

Library and Search render the same card chrome, so the flag pair lives in one header constant (dgui::kCardChildFlags) rather than being spelled twice. The test drives ImGui's real wheel path with that constant, so an ImGui upgrade that changes bubbling semantics fails the suite instead of silently freezing the grid again.