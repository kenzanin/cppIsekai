# manga-cache-clear Specification

## Requirements


### Requirement: REQ-CACHE-CLEAR-1

The system SHALL expose a Clear cache action on the manga detail page in both the Web UI and the DGUI desktop UI. The action MUST reuse the existing `POST /plugins/cache-clear` endpoint with a `{plugin}` body, scoped to the current title's plugin, and then reload the title detail. Failure MUST surface a toast (Web) / status message (DGUI) and MUST NOT silently succeed.

#### Scenario: clears-and-reloads

- **WHEN** user clicks Clear cache on manga detail
- **THEN** POST /plugins/cache-clear {plugin} then title reloads; errors surfaced