## ADDED Requirements

### Requirement: REQ-FETCH-001

The host MUST use exactly one HTTP engine (wreq via dlopen) for every plugin and image request.

#### Scenario: engine unavailable

- **WHEN** fetch_wreq_lib is empty or the library cannot be loaded
- **THEN** every request fails with an error naming fetch_wreq_lib and no fallback engine runs

#### Scenario: cross-family profiles

- **WHEN** plugins request chrome and firefox profiles in the same process
- **THEN** both succeed through the one loaded library

### Requirement: REQ-FETCH-002

Profile names MUST be wreq keys; legacy curl-style names MUST map through one table and an empty profile MUST resolve to the engine default chrome_149.

#### Scenario: legacy pin

- **WHEN** a manifest pins chrome116 or ff153
- **THEN** the request runs as chrome_149 or firefox_147 respectively

#### Scenario: exact key

- **WHEN** a manifest pins chrome_131
- **THEN** the request runs as chrome_131 unchanged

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

