## MODIFIED Requirements

### Requirement: REQ-IMG-10

The host SHALL expose an image cache clear action scoped to a single (plugin, slug) and an all-images clear action; UI actions SHALL report the result and refresh the affected view.

#### Scenario: per-title clear

- **WHEN** a user presses Clear image cache on a manga detail page
- **THEN** POST /api/cache/clear-images {plugin,slug} removes that title's cached pages and reports the removed count

#### Scenario: clear all from settings

- **WHEN** a user presses Clear image cache (all) in Settings
- **THEN** all img/ entries are removed while api envelopes remain

#### Scenario: gui parity

- **WHEN** a DGUI user presses Clear img cache on detail
- **THEN** the route is called and detail reloads so cached counts update

