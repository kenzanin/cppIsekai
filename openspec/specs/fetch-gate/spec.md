# fetch-gate Specification

## Requirements


### Requirement: build-time-fetch-engine-selection

The build SHALL select one fetch engine (chrome, firefox, system) via the xmake `fetch_engine` option and expose the choice to the fetch gate at compile time.

#### Scenario: select firefox at configure time

- **WHEN** xmake f --fetch_engine=firefox
- **THEN** the binary links libcurl-impersonate-ff and uses the firefox function table

### Requirement: linked-engine-sole-call-site

`fetch::sync` SHALL route impersonated requests through the single linked engine table and SHALL NOT dlopen a second impersonate library in the same process.

#### Scenario: no coexistence

- **WHEN** a plugin requests a profile from another family
- **THEN** no second library is loaded and the request uses the linked engine (degraded)

### Requirement: fetch-gate-engine-tlsclient

The fetch gate MUST be able to serve requests through a dlopen'd tls-client shared library when the configured fetch engine is `tlsclient`, keeping a single JSON-text data contract and never loading a second impersonation library into the process.

#### Scenario: configure-time tlsclient selection

- **WHEN** the project is configured with `fetch_engine=tlsclient`
- **THEN** `fetch::sync()` dispatches the request to the tls-client backend and no curl-impersonate library is linked into the binary

#### Scenario: profile mapped to a tls-client profile

- **WHEN** a caller requests profile `ff117` from the tls-client backend
- **THEN** the request is issued with the mapped tls-client firefox profile and the response headers and body are returned unchanged

#### Scenario: foreign-family profile degrades

- **WHEN** a caller requests a profile whose family does not exist in the mapped table
- **THEN** the backend falls back to its default profile instead of failing the request

#### Scenario: missing library fails loudly

- **WHEN** the configured `fetch_tlsclient_lib` path does not exist
- **THEN** the fetch returns an error naming the path and does not silently fall back to another engine

### Requirement: fetch-gate-renderer-branch-preserved

The renderer branch and the plain-request path MUST keep their current behaviour regardless of the selected fetch backend.

#### Scenario: js challenge still goes to the renderer

- **WHEN** a request uses the lightpanda or obscura profile
- **THEN** it is served by the headless renderer and never by the tls-client backend

#### Scenario: plain requests skip impersonation

- **WHEN** a request is marked plain
- **THEN** no profile is applied on either backend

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
### Requirement: REQ-FETCH-003

Per-plugin cookie jars MUST remain host-owned Netscape files that are sent as a Cookie header and updated from Set-Cookie responses.

#### Scenario: seed from disk

- **WHEN** a plugin with a cookie jar file calls fetch
- **THEN** matching unexpired cookies are sent and a cf_clearance survives restart

#### Scenario: persist set-cookie

- **WHEN** a response sets a cookie
- **THEN** the jar file gains that cookie with its domain, path and expiry

### Requirement: REQ-FETCH-004

The image cache fetcher MUST use the same gate as plugin fetches, supporting Range slices via a header and the manifest image_ua/image_referer overrides.

#### Scenario: packed page slice

- **WHEN** a page URL carries #bytes=a-b
- **THEN** one Range request fetches that slice and no curl subprocess runs

#### Scenario: mangadex cdn

- **WHEN** a cover is fetched from uploads.mangadex.org with image_ua curl/8.21.0
- **THEN** the response is the JPEG, not the challenge page

### Requirement: REQ-FETCH-005

The engine library MUST log through the host logger: one line per request and one line per failure, at a level derived from `[log] level`.

#### Scenario: request line at debug

- **WHEN** `[log] level = debug` and a plugin fetches a URL
- **THEN** the daemon log gains one `[fetch] <engine> GET <url> -> <status> <bytes>B <ms>ms` line

#### Scenario: failures always visible

- **WHEN** a request fails and `[log] level = info`
- **THEN** the failure is logged once by the library, naming the engine and URL