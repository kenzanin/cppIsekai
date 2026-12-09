## MODIFIED Requirements

### Requirement: REQ-DGUI-34

The reader canvas offers a visible, clickable way back to the Detail page once the reader steps past the last page of the last chapter, independent of the chrome bar. A chapter end that has a next chapter does not draw the canvas exit: the chrome Next Chapter control covers that step.

#### Scenario: the finished title shows the exit

- **WHEN** the reader steps past the last page of the last chapter and the finished-title overlay is shown
- **THEN** a Back to Detail pill is drawn over the canvas bottom-right and clicking it returns to Detail for the same title

#### Scenario: a chapter end with a next chapter shows no exit

- **WHEN** the visible screen ends a chapter that has a following chapter
- **THEN** no canvas pill is drawn and the chrome Next Chapter control carries the step

#### Scenario: a mid-chapter page shows no exit

- **WHEN** the visible screen is not the end of the title
- **THEN** no pill is drawn and the canvas keeps its tap zones unchanged

#### Scenario: the exit works while chrome is hidden

- **WHEN** the user hid the chrome bar and reaches the end of the title
- **THEN** the pill is still drawn and still clickable

