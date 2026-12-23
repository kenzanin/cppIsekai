# admin-restart Specification

## Requirements


### Requirement: REQ-ADMIN-RESTART-1

The /admin/restart watchdog re-execs the daemon even when the old process never exits on its own.

#### Scenario: watchdog force-kills a wedged parent

- **WHEN** the parent is still alive after the bounded wait
- **THEN** the watchdog sends SIGKILL and proceeds with the re-exec