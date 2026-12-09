# plugins Specification

## Requirements


### Requirement: REQ-PLUGINS-ATSUMARU-ORDER

The atsumaru plugin MUST return chapter pages in reading order: ascending numeric file stem when every page name carries one, otherwise the payload array order.

#### Scenario: numeric stems reorder a shuffled payload

- **WHEN** readChapter.pages arrives with stems 27,8,19 and numbers 0,1,2
- **THEN** pages are returned as 8,19,27

#### Scenario: hash names keep payload order

- **WHEN** readChapter.pages carries hash-named avif files
- **THEN** the returned order equals the array order

#### Scenario: equal keys are stable

- **WHEN** two pages share the same order key
- **THEN** the earlier payload index comes first, so repeated calls agree