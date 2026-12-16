## MODIFIED Requirements

### Requirement: REQ-CFG-REG-1

The config registry SHALL declare per knob the allowed string values (`options`) and whether a change needs a daemon restart (`restart`); every consumer projecting knob metadata SHALL read those fields from the registry projection instead of keeping its own copy.

#### Scenario: Registry is the only enum table

- **WHEN** a value is added to cache.image_format's options in registry.hpp
- **THEN** GET /config reports it and both the web and desktop settings pages offer it with no script edit

#### Scenario: Restart hint comes from the registry

- **WHEN** GET /config is projected
- **THEN** each knob carries restart true only for boot-time knobs (server.port, paths.*, cache.*, log.level) and false for plugin.fetch_profile

#### Scenario: fetch_profile choices unchanged

- **WHEN** the ini sets [plugin] fetch_profiles = chrome116, edge101
- **THEN** GET /config fetch_profiles is exactly those two, and the built-in chrome-family list is returned only when the ini list is absent

