## ADDED Requirements

### Requirement: REQ-PLUGINCONC-1

A plugin manifest MAY declare integer `concurrency` (admitted parallel calls per plugin id). Default 1 preserves solo semantics; 0/negative coerces to 1 with a load warning; >8 clamps to 8 with a load warning. The per-Runtime std::mutex is removed; the per-plugin admission count is the only serialization. Lua runtimes are clamped to solo.

#### Scenario: default solo

- **WHEN** a manifest has no concurrency key
- **THEN** the plugin runs exactly one call at a time; a second concurrent Host::call waits until the first finishes

#### Scenario: sanitize

- **WHEN** concurrency is 0 or negative
- **THEN** it is coerced to 1 with a load warning

#### Scenario: host cap

- **WHEN** concurrency exceeds 8
- **THEN** it is clamped to 8 with a load warning

#### Scenario: lua clamp

- **WHEN** a lua manifest declares concurrency 2
- **THEN** calls still serialize on one state

