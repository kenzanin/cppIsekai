# mangago-pages Specification

## Requirements


### Requirement: REQ-MANGAGO-PAGES-1

Mangago pages decrypts var imgsrcs with AES-128-CBC (key e11adc3949ba59abbe56e057f20f883e, iv 1234567890abcdef1234567890abcdef, ZeroPadding) and returns the real comma-separated image URLs, dropping cspiclink decoys and trailing 1/2 flags.

#### Scenario: reader chapter with imgsrcs

- **WHEN** Mangago chapter HTML contains an encrypted imgsrcs blob
- **THEN** pages returns the decrypted CDN image URLs that answer HTTP 200 image/jpeg

### Requirement: REQ-MANGAGO-PAGES-2

Mangago manifest pins fetch_engine=rci and tls_client.profile=chrome131 so reader HTML fetches succeed reliably.

#### Scenario: manifest fetch pin

- **WHEN** host.http.fetch is called from the mangago plugin
- **THEN** rci chrome131 is used rather than the flaky wreq ok_http4_12 profile