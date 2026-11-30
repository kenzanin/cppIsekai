# fetch-gate Specification

## Requirements


### Requirement: build-time-fetch-engine-selection

The build SHALL select one fetch engine (chrome, firefox, system) via the xmake `fetch_engine` option and expose the choice to the fetch gate at compile time.

#### Scenario: select firefox at configure time

- **WHEN** xmake f --fetch_engine=firefox
- **THEN** the binary links libcurl-impersonate-ff and uses the firefox function table

### Requirement: linked-engine-sole-call-site

`fetch::sync` SHALL route impersonated requests through the single linked engine table and SHALL NOT dlopen a second impersonate library in the same process.

#### Scenario: no coexistence

- **WHEN** a plugin requests a profile from another family
- **THEN** no second library is loaded and the request uses the linked engine (degraded)