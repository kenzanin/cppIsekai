D1: The table generation's chapter title and date live in sibling <td>s, not in the anchor text ("Read"); read row text via host.html.select("tbody > tr") paired by index with the hrefs.
D2: Number from the row via host.text.chapter_num("One Punch Man Chapter 245 ..."), never from the href: the host's first-number fallback picks the "7" in the ww7 host and yields 7 for every chapter.
D3: Title falls back to "Chapter <n>" when the row's chapter_num is present but the label itself has no number (the anchor text is just "Read").
D4: Date from the row via "%b %d, %Y" pattern -> host.text.date_to_iso -> ISO string, matching host.text.date_to_iso usage in en-thunderscan; unparseable dates stay 0.
D5: Non-table generations (tailwind grid, hash ids) keep the existing label/tail path untouched.
D6: Tie-break: table rows win when present; href fallback stays only for non-table selectors.