## ADDED Requirements

### Requirement: REQ-HOST-BROWSER-1

The host.browser backend SHALL support anomalyco/browse relay as an alternative to local Chrome/CDP.

#### Scenario: select browse backend

- **WHEN** config [browser] backend=browse
- **THEN** host.browser.call uses browse relay instead of launching local Chrome

### Requirement: REQ-HOST-BROWSER-2

The browse backend SHALL preserve the existing host.browser.call tool contract (goto, wait, evaluate, seed-jar).

#### Scenario: plugin compatibility

- **WHEN** a plugin calls host.browser.call goto/wait/evaluate
- **THEN** browse backend performs equivalent action via relay tools and returns compatible result strings

