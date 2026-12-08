D1 -- No new view. Migrate mode is AppState state (migrate_from) read by the existing Search view and the existing Detail view: the Search view pre-fills its query box and draws a banner, Detail swaps its unsaved action. A View::Migrate enum would duplicate the whole results grid and its worker.

D2 -- is_migrate_target() gates on detail_origin == View::Search, so a library card opened while a migration is pending keeps its Add to Library action; only a candidate reached from the migrate search page replaces the old entry.

D3 -- The modal goes. MigrateView and parse_migrate_plugins exist only for the plugin/slug form; migrate_request_body stays (Detail posts /api/migrate).

D4 -- Position carry lives in store::migrate_source, inside the same txn: the old reader_positions row is read before the write txn and written for the target after the rekey. The read boundary becomes max(highest read chapter, chapters strictly before the position chapter) -- ch 10 p 5 means 1..9 read and 10 partial, so the position chapter itself is NOT flagged. When the target has no chapter with that number, the nearest earlier chapter takes the position at page 1.

D5 -- Disk images of the old pair are not purged (the route never did; the LRU reclaims them).