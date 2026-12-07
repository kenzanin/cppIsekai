# Anam Knowledge Store: Improvement Suggestions

Identified during the C++ DGUI implementation session (2026-12-07).

## 1. Automatic Reindexing on Write (Eliminate Drift)
- **Problem:** `anam okf_write` updates the canonical SQLite fact table immediately, but leaves the derived search index (FTS5) stale until `anam okf normalize -index -apply` runs. `okf_doctor` reported 86 stale documents in this repo, meaning searches can pull outdated context.
- **Fix:** Hook the index normalization automatically into `okf_write` so stored facts are always indexed on commit.

## 2. Offline-First Embedding Fallback
- **Problem:** `okf_write` rejected a write with `memory_set_apikey must be called before requesting remote embedding` when attempting to write a gotcha without a remote cloud key configured.
- **Fix:** Fall back gracefully to BM25 or local sparse retrieval when remote embedding credentials are absent, rather than blocking memory retention.

## 3. Aggressive Deduplication (Increase Dreamer Cap)
- **Problem:** Intense coding sessions generate rapid revisions and related notes faster than the default dreamer dedupe cap (`ANAM_DREAMER_DEDUPE = 5`) prunes them, leaving multiple near-identical search hits (e.g. reader mode parity).
- **Fix:** Trigger dreamer deduplication automatically on spec archive or when draft/revision counts exceed a threshold.
