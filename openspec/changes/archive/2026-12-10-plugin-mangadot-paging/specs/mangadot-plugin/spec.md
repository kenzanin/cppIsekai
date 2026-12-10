## ADDED Requirements

### Requirement: REQ-MANGADOTPAGING-1

The mangadot plugin search SHALL forward the caller's page and limit parameters to the site's /api/search query and SHALL report total from the site's pagination.total_results (falling back to the item count when pagination is absent).

#### Scenario: page forwarded

- **WHEN** search is called with page=2, limit=24
- **THEN** the site query contains limit=24&page=2 and the returned items are the site's page 2

#### Scenario: defaults

- **WHEN** search is called without page or limit
- **THEN** the site query contains limit=28&page=1

#### Scenario: total is site-wide

- **WHEN** the site reports pagination.total_results=1141
- **THEN** the search response data.total is 1141 regardless of returned item count

#### Scenario: float bridge numbers

- **WHEN** page/limit arrive as float-encoded JSON numbers (2.0)
- **THEN** the site query renders page=2, not page=2.0

