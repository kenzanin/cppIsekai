# src-layout-soc Specification

## Requirements


### Requirement: REQ-SRC-LAYOUT-SOC-1

Source layout SHALL separate core domain/runtime, transport, and UI into distinct folder trees without changing runtime behavior.

#### Scenario: transport isolated

- **WHEN** Crow HTTP code is inspected
- **THEN** it lives under src/transport/http

#### Scenario: ui isolated

- **WHEN** desktop UI code is inspected
- **THEN** dgui and dgui2 live under src/ui/

#### Scenario: no behavior change

- **WHEN** build and tests run
- **THEN** xmake build and xmake test pass with zero new warnings