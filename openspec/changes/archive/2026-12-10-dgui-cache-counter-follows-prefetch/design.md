## Decisions

### D1. Poll, not push

Detail already owns a background worker and a generation counter; a poll reuses both. A server push would need a new transport for a table that is only interesting for ~30s after a page turn.

### D2. Arm on the reader save, not on Detail focus

Arming whenever Detail renders would poll forever on a table nothing is writing to. The reader position save is the only signal that the prefetch worker has work.

### D3. Grace runs from the last movement

The reload's own sample lands before the worker writes anything, so the first polls are quiet by construction. The poll disarms after kCountersGrace (30s) with no movement; movement re-arms it.

### D4. The poll merges counters, never flags

A poll can land between a skip click and its POST reply, so flags on a row with action_pending are left alone; counters always merge.

### D5. No position-save debounce

The original proposal claimed two reader window lines per page turn. The daemon log disproves it: consecutive lines carry distinct p= values and timestamps, i.e. separate page turns. The worker coalesces pending nudges, so no duplicate fetch exists. Requirement dropped rather than implemented against a false premise.

## Verification

- xmake test -- 24/24, including test_state_fields and the new test_dgui cases.
- Live: POST /chapter/state for mangafire v9792 returns cached 10 for 9436211 and cached 6 for 7451002 -- chapters with files on disk and no chapter_pages rows.