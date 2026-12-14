## MODIFIED Requirements

### Requirement: REQ-TOONZ-7

pages MUST harvest the full image list from the reader page's RSC payload, not from rendered DOM img elements; relative paths MUST be deduped, sorted by numeric stem where present, and resolved under /uploads/.

#### Scenario: all pages from RSC payload

- **WHEN** a reader HTML payload contains 17 chapter image paths but only 5 rendered img elements
- **THEN** page_paths returns every unique `chapters/...` relative path in numeric order, and pages returns the full `/uploads/...` URL list

#### Scenario: hash-named fallback

- **WHEN** filenames carry no numeric stem
- **THEN** page_paths keeps payload order instead of inventing a numeric sort

