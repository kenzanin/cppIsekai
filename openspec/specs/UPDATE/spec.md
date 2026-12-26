# UPDATE Specification

## Requirements


### Requirement: REQ-UPDATE-1

Auto-update candidates never include pinned manga whose stored status is Complete (or a passthrough containing 'complete').

#### Scenario: completed title never candidate

- **WHEN** saved manga is pinned with status Completed
- **THEN** update_candidates returns rows without that slug

### Requirement: REQ-CH-SORT-1

ChapterSeed and ChapterEntity gain a sort_key string field; chapters_upsert stores it; chapters_fingerprint includes it so sort-key changes trigger re-sync.

#### Scenario: plugin emits sort_key

- **WHEN** chapters_upsert called with ChapterSeed.sort_key set
- **THEN** sort_key is persisted and chapters_list returns rows ordered by sort_key

#### Scenario: plugin omits sort_key

- **WHEN** chapters_upsert called with empty sort_key
- **THEN** chapters_list falls back to number + chapter_id ordering

#### Scenario: sort_key change triggers refresh

- **WHEN** same chapter_id/number but different sort_key on re-upsert
- **THEN** chapters_fingerprint differs, pair re-syncs