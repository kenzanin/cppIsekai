## Why

The canvas Back to Detail pill shipped on every chapter end, which puts an exit in front of the reader at a point where the flow continues into the next chapter. The chrome row already offers "Next Chapter" there, and the user asked for the pill only where the title actually ends.

## What Changes

- The canvas exit is reserved for the finished-title overlay: the step past the last page of the last chapter.
- A chapter end that has a next chapter keeps the reader in flow; no canvas pill is drawn.

## Impact

- src/dgui/view_reader.hpp: shows_chapter_exit loses its page_count/view_last parameters and answers from the done flag alone.
- src/dgui/view_reader.cpp: the canvas exit is gated on done only.
- src/dgui/tests/test_dgui.cpp: the reader exit case now pins the title-only rule.