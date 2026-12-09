## ADDED Requirements

### Requirement: REQ-DGUI-34

The reader canvas offers a visible, clickable way back to the Detail page at the last page of a chapter and on the finished-title overlay, independent of the chrome bar.

#### Scenario: last page of a chapter shows the exit

- **WHEN** the visible screen ends the chapter
- **THEN** a Back to Detail pill is drawn over the canvas bottom and clicking it returns to Detail for the same title

#### Scenario: a mid-chapter page shows no exit

- **WHEN** the visible screen is not the last page of the chapter
- **THEN** no pill is drawn and the canvas keeps its tap zones unchanged

#### Scenario: the exit works while chrome is hidden

- **WHEN** the user hid the chrome bar and reaches the last page
- **THEN** the pill is still drawn and still clickable

### Requirement: REQ-DGUI-35

The Settings knob form fills the content area instead of reserving an empty footer band at the bottom.

#### Scenario: the form reaches the bottom edge

- **WHEN** the Settings page is rendered
- **THEN** the knob child is sized to the remaining height and no blank band is left below it

