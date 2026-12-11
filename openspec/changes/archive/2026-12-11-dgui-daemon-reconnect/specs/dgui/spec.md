## ADDED Requirements

### Requirement: REQ-DGUI-37

The desktop GUI recovers from a daemon restart without a relaunch: it probes GET /health from the main loop, reports the real liveness in the sidebar, and reloads the visible page once the daemon is back.

#### Scenario: a failed request starts the reconnect loop

- **WHEN** a view request fails with status 0
- **THEN** the daemon reads as offline and the loop probes /health every 2s instead of sleeping on events

#### Scenario: a probe flips the daemon back online

- **WHEN** /health answers 200 with ok:true while the daemon was offline
- **THEN** the status line reads Online, every view drops its loaded latch, and failed textures are retried so the visible page refetches

#### Scenario: the online status does not lie

- **WHEN** the daemon dies while the user is idle on a loaded page
- **THEN** the periodic probe reports it offline within the 15s cadence

#### Scenario: the Reconnect button probes on demand

- **WHEN** the user clicks Reconnect in the sidebar footer
- **THEN** a GET /health is issued immediately and the status line updates without waiting for the timer

#### Scenario: plugin labels fill in after an offline launch

- **WHEN** the daemon was unreachable at launch and the first probe succeeds
- **THEN** plugin names are fetched so the sidebar and cards stop showing raw slugs

