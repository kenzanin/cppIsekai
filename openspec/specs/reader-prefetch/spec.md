# reader-prefetch Specification

## Requirements


### Requirement: REQ-READER-PREFETCH-1

The prefetch window stops walking chapters when a chapter yields no page list.

#### Scenario: empty chapter ends the walk

- **WHEN** pages_of returns nothing for a chapter after the anchor
- **THEN** window_parts stops and does not visit later chapters

#### Scenario: finished chapter still advances

- **WHEN** the anchor chapter has pages but the position is past its last page
- **THEN** the window continues into the next chapter