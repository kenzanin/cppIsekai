# plugin-manifest Specification

## Requirements


### Requirement: REQ-PLUGIN-MANIFEST-1

Plugin manifests MUST declare image_engine as tls_client or curl_impersonate, with optional image_profile; legacy strings normalize with a warning.

#### Scenario: explicit enum

- **WHEN** a manifest sets image_engine curl_impersonate and image_profile chrome150
- **THEN** image fetches use the curl-impersonate CLI with chrome150

#### Scenario: legacy cli prefix

- **WHEN** a manifest still contains cli:chrome150
- **THEN** the loader normalizes to curl_impersonate/chrome150 and warns

#### Scenario: all compliant

- **WHEN** all manifests are scanned
- **THEN** no cli: prefix or bare curl-style image_engine remains

### Requirement: REQ-MANIFEST-001

Plugin manifests MUST NOT declare an image engine; image_profile is the only image-fetch knob besides image_ua/image_referer.

#### Scenario: no engine field

- **WHEN** the plugin tree is scanned
- **THEN** no manifest carries image_engine and images still load for harimanga and madaradex