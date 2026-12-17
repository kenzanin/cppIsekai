## ADDED Requirements

### Requirement: REQ-DGUI-48

In the dgui reader canvas, ArrowDown/ArrowUp MUST pan the visible image by 80% of the pane before turning the page: a page turn happens only when the pan is already at the edge (or the page fits). In webtoon mode they MUST scroll the strip instead. Left/Right page turns stay unchanged.

#### Scenario: down pans a tall page

- **WHEN** a fit-width page is taller than the canvas and the user presses ArrowDown
- **THEN** pan.y moves 80% of the canvas height further down (clamped) and the page does not change

#### Scenario: down at the bottom turns the page

- **WHEN** the page is already scrolled to its bottom edge and the user presses ArrowDown
- **THEN** the reader advances one screen

#### Scenario: fits means page directly

- **WHEN** a fit-height page has no vertical overflow and the user presses ArrowUp
- **THEN** the reader goes back one screen

#### Scenario: webtoon scrolls

- **WHEN** mode is webtoon and the user presses ArrowDown
- **THEN** the strip scrolls down and the page number follows the topmost visible row

