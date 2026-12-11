## ADDED Requirements

### Requirement: REQ-DGUI-42

The DGUI library and search grid cards SHALL be child windows that never consume the mouse wheel, so a wheel over a card scrolls the enclosing grid.

#### Scenario: wheel over a cover

- **WHEN** the pointer rests over a card cover and the user turns the wheel
- **THEN** the enclosing LibraryGridScroll or SearchGridScroll scrolls and the card itself never scrolls

#### Scenario: wheel between cards

- **WHEN** the pointer rests on grid background and the user turns the wheel
- **THEN** the grid scrolls exactly as before

