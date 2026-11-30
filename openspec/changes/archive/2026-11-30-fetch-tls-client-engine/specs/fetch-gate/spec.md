## ADDED Requirements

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

