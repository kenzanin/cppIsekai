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