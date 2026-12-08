# Tasks

- [x] 1.1 store: migrate_source carries the reader position onto the target
- [x] 1.2 store: the read boundary folds in chapters strictly before the position chapter
- [x] 1.3 store test: position carry when the target serves the same chapter number
- [x] 1.4 store test: position chapter stays partial (not flagged read)
- [x] 1.5 store test: target lacks the chapter number, nearest earlier chapter takes it
- [x] 1.6 gui: Search view migrate mode with a prefilled query and a banner
- [x] 1.7 gui: migrate banner cancel clears the migration state
- [x] 1.8 gui: migrate result cards offer Open only
- [x] 1.9 gui: Detail migrate action opens the migrate search
- [x] 1.10 gui: candidate Detail offers Migrate here in place of Add to Library
- [x] 1.11 gui: a successful migration returns to the Library with a refreshed grid
- [x] 1.12 gui: drop the MigrateView modal and its plugin picker
- [x] 1.13 dgui test: migrate target helper
- [x] 1.14 dgui test: start_migrate and the migrate request body
- [x] 1.15 gate: dgui build is zero-warning
- [x] 1.16 gate: test_dgui and the full xmake test suite pass
