## Decisions

- **D1 -- ascending, not newest-first.** The ABI order is the reading order: chapter 1 first. Every consumer that wants newest-first reverses locally, so picking reading order keeps one meaning for data[0].
- **D2 -- the plugin sorts, the host warns.** A host-side sort would hide a plugin bug; materialize_chapters checks the parsed seeds and logs one warning naming plugin and slug, then writes the rows as sent.
- **D3 -- number is the key; ties are free.** Sorting keys on the numeric `number`; rows sharing a number may keep any stable order, which is why comik/comico keep release_at as tie-break.
- **D4 -- document order is not an excuse.** A plugin that scans a page in DOM order inherits whatever the site renders; those plugins now sort explicitly (19 had no sort at all, including the shared mangahub engine).

## Verification

- tests/test_http_enrich.cpp: ascending is silent, newest-first warns once, rows still land.
- Live: chapters per changed plugin return ascending numbers.