## ADDED Requirements

### Requirement: REQ-FETCH-005

The engine library MUST log through the host logger: one line per request and one line per failure, at a level derived from `[log] level`.

#### Scenario: request line at debug

- **WHEN** `[log] level = debug` and a plugin fetches a URL
- **THEN** the daemon log gains one `[fetch] <engine> GET <url> -> <status> <bytes>B <ms>ms` line

#### Scenario: failures always visible

- **WHEN** a request fails and `[log] level = info`
- **THEN** the failure is logged once by the library, naming the engine and URL

## MODIFIED Requirements

### Requirement: REQ-FETCH-001

The fetch gate MUST route every plugin and image request through the engine library named by `[fetch] lib`, and `[fetch] engine` MUST select the transport: `wreq` (default, browser emulation), `curl` (plain system libcurl, no fingerprint) or `rci` (rust-curl-impersonate, dlopened by the library).

#### Scenario: engine selection

- **WHEN** `[fetch] engine = curl` and a plugin fetches
- **THEN** the request is issued with no emulation profile and the boot log names the engine and library path

#### Scenario: missing library

- **WHEN** `[fetch] lib` is empty or the library cannot be loaded
- **THEN** every request fails with an error naming `fetch_lib` and no fallback engine runs

### Requirement: REQ-FETCH-002

Profile names MUST be resolved by the engine library (`isekai_profile_canonical`); the host MUST NOT keep a profile mapping table. A name the engine cannot resolve MUST fall back to that family's newest profile for `ff*`/`tor*` spellings, and to the engine's newest profile otherwise, with the Chrome ceiling read from the library's own profile list.

#### Scenario: canonical spelling

- **WHEN** a manifest pins `chrome_131`, `firefox_135` or `okhttp3_9`
- **THEN** the request runs as `chrome131`, `firefox135` and `ok_http3_9` respectively

#### Scenario: over-ceiling pin

- **WHEN** a manifest pins `chrome_150` on the wreq engine
- **THEN** the request runs as the engine's newest Chrome (`chrome149`) and the library logs no resolution error

#### Scenario: family shorthand

- **WHEN** a manifest pins `ff153` or `tor145`
- **THEN** the request runs as `firefox147`

