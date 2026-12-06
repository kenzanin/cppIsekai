## ADDED Requirements

### Requirement: REQ-IMG-9

The image fetcher MUST treat a 2xx with a non-image content-type as a failed image fetch and retry once without browser emulation, referer or spoofed UA.

#### Scenario: Browser-fingerprinted request hits an edge challenge

- **WHEN** an image URL answers 2xx with a non-image content-type
- **THEN** the fetch retries once plain with an honest UA and serves the image bytes

#### Scenario: Interstitial never reaches the cache

- **WHEN** the first attempt returns 200 text/html
- **THEN** the challenge body is not stored and the retry answer is served instead

#### Scenario: Packed-chapter range page

- **WHEN** the image URL carries #bytes=a-b
- **THEN** the retry keeps the Range header so only that page's bytes are fetched

