## ADDED Requirements

### Requirement: REQ-FETCH-GATE-1

A plugin manifest or its config.json MAY pin the fetch engine for that plugin's outbound requests via `fetch_engine` (flat, or inside `tls_client`). Precedence is call opts > config.json > main.json > host ini/live default. The pin MUST NOT change the process-wide `[fetch] engine` that GET /config reports. An unknown engine name MUST log one warning and fall back to the configured engine.

#### Scenario: manifest pin wins over host default

- **WHEN** a manifest sets fetch_engine=rci while [fetch] engine=wreq
- **THEN** that plugin's request runs on rci and the boot log names the pinned engine

#### Scenario: no pin keeps host default

- **WHEN** a manifest has no fetch_engine key
- **THEN** the request runs on [fetch] engine unchanged

#### Scenario: unknown pin falls back

- **WHEN** a manifest sets fetch_engine=nope
- **THEN** one warning is logged and the request runs on the configured engine

#### Scenario: global config untouched

- **WHEN** a plugin pins rci
- **THEN** GET /config still reports the host [fetch] engine

### Requirement: REQ-FETCH-GATE-2

The host MUST resolve a pinned engine's profile against that engine's own ceiling, and MUST keep one client handle per engine, profile, jar and proxy, so two engines never share a handle.

#### Scenario: per-engine ceiling

- **WHEN** a plugin pins rci with chrome_150 while the host default is wreq
- **THEN** the request uses chrome150 (rci's ceiling), not wreq's chrome149

#### Scenario: no handle sharing

- **WHEN** two plugins use the same profile and jar on different engines
- **THEN** each engine gets its own client handle

