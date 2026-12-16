## ADDED Requirements

### Requirement: REQ-FETCH-006

On the rci engine the host MUST pass proxy and timeout at client construction (rci rejects per-request options), MUST key its client cache by proxy as well as engine, profile and jar, and MUST keep cookies host-owned: the Cookie header comes from the Netscape jar and Set-Cookie is merged back into it, never exported from or imported into the rci internal jar.

#### Scenario: proxy rides the client

- **WHEN** `[fetch] engine = rci` and a proxy is configured and a request runs with a timeout
- **THEN** the client is created once per (profile, jar, proxy) with `{"timeout_ms":..,"proxy":..}` and the request passes no per-request opts

#### Scenario: cookie jar host-owned

- **WHEN** two requests to different hosts share the jar file
- **THEN** each request sends only the cookies the host-owned jar matches for its host

#### Scenario: rci binary missing

- **WHEN** `[fetch] engine = rci` and librust_curl_impersonate_ffi.so cannot be loaded
- **THEN** requests fail with an error naming the rci library and do not silently fall back to wreq

## MODIFIED Requirements

### Requirement: REQ-FETCH-001

The fetch gate MUST route every plugin and image request through the engine library named by `[fetch] lib`, and `[fetch] engine` MUST select the transport: `wreq` (default, browser emulation), `curl` (plain system libcurl, no fingerprint) or `rci` (curl-impersonate, needs librust_curl_impersonate_ffi.so next to the library). Any other value MUST log one warning and run `wreq`.

#### Scenario: engine selection

- **WHEN** `[fetch] engine = curl` and a plugin fetches
- **THEN** the request is issued with no emulation profile and the boot log names the engine and library path

#### Scenario: missing library

- **WHEN** `[fetch] lib` is empty or the library cannot be loaded
- **THEN** every request fails with an error naming `fetch_lib` and no fallback engine runs

#### Scenario: rci selected

- **WHEN** `[fetch] engine = rci` and the rci binary is present
- **THEN** requests run on engine 3 and the boot log names rci

#### Scenario: unknown engine name

- **WHEN** `[fetch] engine = something-else`
- **THEN** the boot log warns once and every request runs on `wreq`

### Requirement: REQ-FETCH-002

Profile names MUST be resolved by the engine library (`isekai_profile_canonical`) for the selected engine; the host MUST NOT keep a profile mapping table. A name the engine cannot resolve MUST fall back to that family's newest profile for `ff*`/`tor*` spellings, and to the selected engine's newest profile otherwise, with the Chrome ceiling read from that engine's own profile list.

#### Scenario: canonical spelling

- **WHEN** a manifest pins `chrome_131`, `firefox_135` or `okhttp3_9`
- **THEN** the request runs as `chrome131`, `firefox135` and `ok_http3_9` respectively

#### Scenario: over-ceiling pin on wreq

- **WHEN** a manifest pins `chrome_150` and the engine is wreq
- **THEN** the request runs as `chrome149` and the library logs no resolution error

#### Scenario: pin beyond wreq on rci

- **WHEN** a manifest pins `chrome_150` and the engine is rci
- **THEN** the request runs as `chrome150`

#### Scenario: family shorthand

- **WHEN** a manifest pins `ff153` or `tor145`
- **THEN** the request runs as the engine's newest firefox profile

