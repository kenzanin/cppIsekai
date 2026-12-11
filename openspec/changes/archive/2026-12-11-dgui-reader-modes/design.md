# Design

## D1 - four modes, one enum
`ReadMode { Webtoon, Paged, SpreadH, SpreadV }`; `mode_string` emits the Web tokens
(`webtoon|paged|spread-h|spread-v`) so /reader/position stays byte-identical to the Web reader and
the Web can restore a desktop choice. `parse_mode` accepts all four plus the legacy `spread`.

## D2 - view grouping is a pure function
`view_ranges(count, mode, anchor)` returns `[first,last]` per screen: one page per view for
webtoon/paged, pairs for spread-h/spread-v. Spread pairing is anchored at the page that was open when
spread was entered (mirrors the Web `pairFrom`), so switching paged page 3 to spread keeps 3 and 4
together; pages before the anchor keep plain (1,2)(3,4) pairing. Being a free function it is unit
tested without a GL context.

## D3 - webtoon draws a continuous strip, not one page per screen
The canvas keeps the current page's x-centre and stacks pages vertically from the current page's top
edge, drawing neighbours above and below so the strip can be wheel-scrolled. Pan is a document
offset: `clamp_pan` is bypassed for webtoon (the strip is taller than the canvas by design), and
the position save keeps recording the topmost visible page, which is what the Web does.

## D4 - end of chapter
`chapter_end(count, page)` is true on the last page of any chapter. The reader draws an
end-of-chapter hint on the canvas and offers Next Chapter (or Finish on the last chapter) in the page
bar. Stepping past the last page of the last chapter sets an end-of-title state showing a Done notice
with a Back to Detail action, matching the Web overlay.

## D5 - resume in every mode
`page` stays the first page of the visible view (Web parity), so a spread resumed from /api/position
reopens the pair that contains the stored page.