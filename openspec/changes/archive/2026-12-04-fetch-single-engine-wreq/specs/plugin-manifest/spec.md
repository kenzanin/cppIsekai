## MODIFIED Requirements

### Requirement: REQ-MANIFEST-001

Plugin manifests MUST NOT declare an image engine; image_profile is the only image-fetch knob besides image_ua/image_referer.

#### Scenario: no engine field

- **WHEN** the plugin tree is scanned
- **THEN** no manifest carries image_engine and images still load for harimanga and madaradex

