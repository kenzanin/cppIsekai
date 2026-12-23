## ADDED Requirements

### Requirement: REQ-PLUGIN-3

A disabled plugin SHALL keep serving local data (library, saved detail, stored chapters, stored pages, cached images) while any operation requiring the website returns ok:false with error plugin disabled (no new connection) immediately and makes no connection.

#### Scenario: disabled plugin library stays visible

- **WHEN** the plugin is disabled and GET /api/library is called
- **THEN** the plugin's saved titles still appear with 200

#### Scenario: disabled plugin cached pages serve

- **WHEN** a chapter with stored chapter_pages rows is requested
- **THEN** 200 returns the stored page list

#### Scenario: disabled plugin uncached pages refuse

- **WHEN** a chapter with no stored page rows is requested
- **THEN** 404 with error plugin disabled (no new connection) in milliseconds

#### Scenario: disabled plugin search refuses

- **WHEN** the plugin search endpoint is called
- **THEN** ok:false with error plugin disabled (no new connection)

#### Scenario: disabled plugin image cache hit serves miss refuses

- **WHEN** GET /cache/img requests a cached image or an uncached image
- **THEN** cached returns 200 bytes from disk uncached returns 404 without fetching

