# UI Specification

## Requirements


### Requirement: REQ-UI-1

Status chips Pin/Done/Ongoing/Hiatus/Canceled/Completed render as inline SVG icon badges with title tooltips instead of text labels, on library cards and detail header.

#### Scenario: library card shows icon chips

- **WHEN** a manga card has pinned/done/ongoing status flags set
- **THEN** the card shows inline SVGs with title attributes and no Pin/Done/Ongoing text labels

#### Scenario: detail header shows icon chips

- **WHEN** manga detail has Done/Ongoing/Completed flags set
- **THEN** the header shows inline SVG chips with title attributes instead of Done/Ongoing/Completed text

### Requirement: REQ-CH-SORT-2

Library and detail chapter lists honor plugin sort order; no host-side re-sort that can flip 6-1/6-2.

#### Scenario: detail chapter list order

- **WHEN** GET /api/chapters/<plugin>/<slug> after upsert with sort_key
- **THEN** response chapter order matches plugin sort_key order

#### Scenario: backward compatibility

- **WHEN** existing DB rows have empty sort_key
- **THEN** ordering falls back to number + chapter_id (no regression)