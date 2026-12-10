## ADDED Requirements

### Requirement: REQ-PLUGINS-CHAPTERS-ASC

A plugin that declares the `chapters` capability MUST return its chapter list ordered ascending by numeric `number`, chapter 1 first, whatever order the source site renders; rows sharing a number MAY keep any stable order. Sorting is the plugin's responsibility: the host SHALL NOT re-sort the list, and it SHALL log a warning naming the plugin when a chapters response is not ascending.

#### Scenario: Source renders newest-first

- **WHEN** a plugin parses a chapter list the site renders newest-first
- **THEN** the returned data is ascending by number, chapter 1 first

#### Scenario: Source renders in no particular order

- **WHEN** a plugin parses a list whose document order is arbitrary
- **THEN** the plugin sorts it explicitly before returning, chapter 1 first

#### Scenario: Response arrives unsorted

- **WHEN** a plugin returns chapters that are not ascending by number
- **THEN** the host logs a warning naming the plugin and serves the list unchanged

#### Scenario: Rows share a number

- **WHEN** several group uploads carry the same chapter number
- **THEN** the rows stay adjacent and the list is still non-decreasing

