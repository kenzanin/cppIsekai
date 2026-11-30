# fetch-profile-persistence Specification

## Requirements


### Requirement: plugin-fetch-persistence

All tls-client-related settings (profile, user agent, header order, redirects, timeout, proxy, and any fields the tls-client shim forwards) MUST be persistable per plugin in `main.json` (plugin defaults) and/or `config.json` (user overrides), with effective precedence: per-call opts > config.json > main.json > host ini `plugin.fetch_profile` > live default. Unknown keys MUST be ignored; invalid values MUST warn and be ignored, never block plugin load or fetch.

#### Scenario: 

- **WHEN** A plugin ships main.json with fetch_profile/user_agent/tls_client keys
- **THEN** Plugin defaults apply to its fetches when the call omits them

#### Scenario: 

- **WHEN** A plugin has config.json overriding fetch keys from main.json
- **THEN** config.json wins over main.json; per-call opts still wins over both

#### Scenario: 

- **WHEN** A key is missing everywhere
- **THEN** Host ini plugin.fetch_profile / live default applies