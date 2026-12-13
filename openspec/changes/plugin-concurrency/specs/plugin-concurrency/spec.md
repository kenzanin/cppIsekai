## ADDED Requirements

### Requirement: REQ-plugin-concurrency-1

A plugin manifest MAY declare integer `concurrency` (admitted parallel calls per plugin id). Default 1 preserves today's solo semantics; 0/negative coerces to 1 with a load warning; >8 clamps to 8 with a load warning. The per-Runtime std::mutex is removed; the per-plugin admission count is the only serialization.

#### Scenario: default solo

- **WHEN** a manifest has no concurrency key
- **THEN** the plugin still runs exactly one call at a time; a second concurrent Host::call to it waits until the first finishes

#### Scenario: manifest concurrency admits N

- **WHEN** a manifest declares concurrency N (1..8)
- **THEN** N calls run at once; call N+1 blocks until a running call releases

#### Scenario: sanitize

- **WHEN** concurrency is 0 or negative
- **THEN** it is coerced to 1 with a load warning

#### Scenario: host cap

- **WHEN** concurrency exceeds 8
- **THEN** it is clamped to 8 with a load warning

### Requirement: REQ-plugin-concurrency-2

Overlapping Host::call to one plugin run concurrently up to the manifest concurrency; calls beyond the limit wait for a free slot. Verified with a timing test: concurrency-2 fixture (sleep-latch lua), two overlapping calls finish in ~one sleep (not two), third call waits.

#### Scenario: two overlapping calls overlap

- **WHEN** two Host::call invocations for the same concurrency-2 plugin overlap in time
- **THEN** both return ok within the test deadline (combined wall time of one call, not the sum)

#### Scenario: third waits

- **WHEN** a third call starts while two are running
- **THEN** it does not complete until one of the first two returns

#### Scenario: default plugin still solo

- **WHEN** two overlapping calls hit the stock `good` fixture (default solo)
- **THEN** a start-latch test proves call 2 completes only after call 1 returns (existing serialized behavior unchanged)

