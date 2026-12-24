D1: one cache::chapter_id_suffix(id) helper (last 8 chars, trailing separators stripped, slash and backslash replaced by _) is shared by page_rel, /chapter/state, chapter_cached and the UI export dir key.
D2: /chapter/state matches chapter dirs by suffix, not by reconstructing chNNN from the id.
D3: boot migration flattens nested legacy chapter dirs into flat underscore names and, when a ch000-<suffix> dir competes with a nonzero chNNN-<suffix> dir, merges into the highest chapter number.
D4: /cache/img parses fractional ch as its integer prefix (13.3 -> 13), matching reader worker placement.
D5: per-chapter CBZ export filters by exact chNNN-<suffix> dir derived from the chapter id.