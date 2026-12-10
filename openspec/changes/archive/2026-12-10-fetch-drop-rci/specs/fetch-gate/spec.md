## MODIFIED Requirements

### Requirement: REQ-FETCH-001

The fetch gate MUST route every plugin and image request through the engine library named by `[fetch] lib`, and `[fetch] engine` MUST select the transport: `wreq` (default, browser emulation) or `curl` (plain system libcurl, no fingerprint). Any other value MUST log one warning and run `wreq`.

#### Scenario: engine selection

- **WHEN** `[fetch] engine = curl` and a plugin fetches
- **THEN** the request is issued with no emulation profile and the boot log names the engine and library path

#### Scenario: missing library

- **WHEN** `[fetch] lib` is empty or the library cannot be loaded
- **THEN** every request fails with an error naming `fetch_lib` and no fallback engine runs

#### Scenario: retired engine name

- **WHEN** `[fetch] engine = rci` (a name from before the rci drop)
- **THEN** the boot log warns once and every request runs on `wreq`

