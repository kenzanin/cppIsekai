# dgui-ui Specification

## Requirements


### Requirement: REQ-DGUI-UI-001

Dim Cover button visual state: SVG icon appears in header action row; :class toggles zinc/sky colors based on detail.status_flags & 64; :title/aria-label changes; x-show on <line> element controls line visibility; paintDim JS no longer overwrites button textContent

#### Scenario: Dim on

- **WHEN** detail.status_flags & 64 is true
- **THEN** Button shows sky-colored SVG with line hidden

#### Scenario: Dim off

- **WHEN** detail.status_flags & 64 is false
- **THEN** Button shows zinc-colored SVG with line visible