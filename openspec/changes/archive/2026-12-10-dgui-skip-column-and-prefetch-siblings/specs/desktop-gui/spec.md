## ADDED Requirements

### Requirement: REQ-DGUI-13

The Detail chapter table MUST render the Skip toggle immediately after the chapter number column, so a row reads [number][skip][title][date][pages][cached][read][cbz]. The column order MUST come from one declarative list shared with the tests.

#### Scenario: Skip sits next to the number

- **WHEN** the Detail chapter table is rendered
- **THEN** the Skip checkbox is the second column, directly after the number

#### Scenario: The rest of the row keeps its order

- **WHEN** the table is rendered
- **THEN** title, date, pages, cached, read and cbz follow in that order

#### Scenario: Skip still toggles the chapter

- **WHEN** the user clicks the Skip checkbox of a row
- **THEN** the same /chapter/<id>/skip call fires as before

