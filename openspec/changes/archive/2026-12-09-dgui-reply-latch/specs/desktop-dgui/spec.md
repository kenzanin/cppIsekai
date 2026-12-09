## ADDED Requirements

### Requirement: REQ-DGUI-32

Every dgui one-shot request latch MUST be cleared when its reply arrives, whether or not the reply's generation is still live, and the view MUST apply the payload only for a live generation.

#### Scenario: stale reply frees the latch

- **WHEN** a position save is in flight and the reader switches chapter before the reply lands
- **THEN** the reply is discarded but saving_ is clear, so the next page turn posts again

#### Scenario: read mark flips after the fix

- **WHEN** the reader pages to the last page of a chapter
- **THEN** the position POST runs, chapter_read_max_bump reaches the page count and the chapter flips to read

#### Scenario: detail buttons stay live

- **WHEN** a pin or refresh reply lands after the detail generation moved on
- **THEN** the pending flag is clear and the button is usable again

