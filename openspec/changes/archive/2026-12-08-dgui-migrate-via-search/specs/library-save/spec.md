## ADDED Requirements

### Requirement: REQ-LIBRARY-SAVE-01

`POST /api/migrate` SHALL carry the reader position of the replaced entry onto the target in the same transaction that rekeys the saved row: the target resumes at the same chapter number and page, and every target chapter strictly before the position chapter becomes read. When the target serves no chapter with that number, the nearest earlier chapter takes the position at page 1. The read boundary remains the union of the source's read chapters and the chapters before the position chapter, OR-ed onto the target's existing flags.

#### Scenario: position resumes

- **WHEN** the old entry was left at chapter 10 page 5 and the target serves chapter 10
- **THEN** the target's reader position is chapter 10 page 5 and chapters 1..9 are read

#### Scenario: position chapter stays partial

- **WHEN** the old entry was left at chapter 10 page 5 without chapter 10 being read
- **THEN** the target's chapter 10 is not flagged read

#### Scenario: target lacks the chapter

- **WHEN** the target serves no chapter 10
- **THEN** the nearest earlier chapter holds the position at page 1

