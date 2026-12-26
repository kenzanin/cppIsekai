# Tasks

- [x] 1.1 Add sort_key to ChapterSeed struct (store.hpp)
- [x] 1.2 Add sort_key to ChapterEntity struct + table column (store_internal.hpp)
- [x] 1.3 Add sort_key migration in store_core.cpp
- [x] 1.4 Update chapters_fingerprint to include sort_key
- [x] 1.5 Update chapters_upsert to persist sort_key
- [x] 1.6 Update chapters_list to sort by sort_key (ephemeral + SQLite)
- [x] 1.7 Add unit test for sort_key ordering + fallback
- [x] 1.8 Build + xmake test green
- [x] 1.9 Verify live via /api/chapters
- [x] 1.10 Archive spec change
