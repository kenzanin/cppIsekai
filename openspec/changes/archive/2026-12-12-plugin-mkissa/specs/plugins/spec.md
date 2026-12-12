## ADDED Requirements

### Requirement: REQ-PLUGINS-1

The mkissa plugin implements the AllAnime AA-crypto chain locally: bootstrap HMAC boot token, lane-key derivation, aaReq request attestation and AES-GCM response decryption, using the host.crypto/host.codecs cores.

#### Scenario: bootstrap derives lane keys

- **WHEN** the plugin bootstraps lane k9 with a computed HMAC boot header
- **THEN** mask + lane keys match the goldens; x-aa-boot matches the bundle output; bootstrap 200 with partB

#### Scenario: aaReq signs chapterPages

- **WHEN** a chapterPages GET carries the signed aaReq + x-build-id
- **THEN** live chapterPages GET returns 200 with a tobeparsed blob

#### Scenario: tobeparsed decrypts

- **WHEN** the plugin splits ver/iv/ct/tag and decrypts with the lane key
- **THEN** edges[].pictureUrls are absolute https URLs in reading order

### Requirement: REQ-PLUGINS-2

The mkissa plugin exposes search/detail/chapters/pages with the canonical ABI shapes; search and detail use plain persisted GET queries; chapters uses the inline POST query for availableChaptersDetail.

#### Scenario: search maps persisted query rows

- **WHEN** the host probes search?q=isekai&page=1
- **THEN** items carry id/name/cover/status/tags and total reflects the site pager

#### Scenario: detail reads the manga query

- **WHEN** the host probes detail with a manga id
- **THEN** name, authors, description, status and cover resolve; unknown passes as unknown

#### Scenario: chapters from availableChaptersDetail

- **WHEN** the host probes chapters with a manga id
- **THEN** ascending ids like <mangaId>/chapter-31-sub with numeric fields, decimal strings kept

### Requirement: REQ-PLUGINS-3

host.crypto gains aes_gcm_encrypt(iv_hex, plaintext, key_hex) -> ciphertext||tag hex, mirroring the decrypt core (GHASH + CTR machinery shared, tag verified against decrypt round-trip + NIST vector).

#### Scenario: encrypt core matches NIST vector

- **WHEN** aes_gcm_encrypt runs the NIST SP 800-38D single-block vector
- **THEN** the core reproduces the published ciphertext+tag

#### Scenario: encrypt/decrypt round-trip

- **WHEN** round-tripped through the existing decrypt core
- **THEN** aes_gcm_decrypt(aes_gcm_encrypt(iv, pt, key)) == pt; wrong tag yields nil

