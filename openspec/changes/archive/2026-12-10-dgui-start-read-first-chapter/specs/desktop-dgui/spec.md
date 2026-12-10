## MODIFIED Requirements

### Requirement: REQ-DGUI-12

The Detail view MUST expose one primary read action whose label reflects resume state: `Continue Read (Ch. N)` when GET /api/position returns a chapter that maps to a loaded chapter, `Start Read (Ch. N)` otherwise. When there is no stored position the action MUST open the lowest-numbered chapter (the first chapter), matching the Web detail, picked by chapter number rather than by row so the plugin's payload order cannot change the target. The label MUST name the chapter it will open and the button MUST open that chapter.

#### Scenario: position maps to a loaded chapter

- **WHEN** GET /api/position reports ch=10 and chapter 10 is in the chapter list
- **THEN** the label reads `Continue Read (Ch. 10)` and the click opens chapter 10

#### Scenario: no position

- **WHEN** GET /api/position reports no chapter and the list holds chapters 1..22 in any order
- **THEN** the label reads `Start Read (Ch. 1)` and the click opens chapter 1

