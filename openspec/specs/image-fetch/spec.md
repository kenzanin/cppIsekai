# image-fetch Specification

## Requirements


### Requirement: REQ-IMAGE-FETCH-1

The image predicate must accept a 2xx `application/octet-stream` response whose body carries a recognized image signature, so range-sliced packed chapters load.

#### Scenario: packed range is accepted

- **WHEN** a 206 application/octet-stream body starts with RIFF/WEBP, PNG, JPEG, GIF or an ftyp box
- **THEN** the fetcher returns the body to the cache

#### Scenario: interstitial still refused

- **WHEN** a 200 text/html body is checked
- **THEN** the predicate is false

#### Scenario: header lies about image type

- **WHEN** a 200 image/png body starts with HTML
- **THEN** the predicate is false

### Requirement: REQ-IMAGE-FETCH-2

Live reimanga range-sliced pages load in the reader; no regression to the MangaDex challenge fallback.

#### Scenario: reimanga chapter renders

- **WHEN** the reader requests a reimanga #bytes page URL
- **THEN** /cache/img returns 200 image/webp