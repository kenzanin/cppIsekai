## ADDED Requirements

### Requirement: REQ-DGUI-12

The Detail view MUST expose one primary read action whose label reflects resume state: `Continue Read (Ch. N)` when GET /api/position returns a chapter that maps to a loaded chapter, `Start Read (Ch. N)` otherwise. The label MUST name the chapter it will open and the button MUST open that chapter.

#### Scenario: position maps to a loaded chapter

- **WHEN** GET /api/position reports ch=10 and chapter 10 is in the chapter list
- **THEN** the label reads `Continue Read (Ch. 10)` and the click opens chapter 10

#### Scenario: no position

- **WHEN** GET /api/position reports no chapter
- **THEN** the label reads `Start Read (Ch. 22)` naming the highest chapter number

### Requirement: REQ-DGUI-13

In the chapter table the number cell and the title cell MUST both open the reader for that chapter (the separate Read button MUST NOT exist). Hovering either cell MUST show a read tooltip.

#### Scenario: click the number cell

- **WHEN** the user clicks the chapter number of row 9
- **THEN** the reader opens that chapter at page 1

#### Scenario: click the title cell

- **WHEN** the user clicks the chapter title of row 20
- **THEN** the reader opens that chapter

### Requirement: REQ-DGUI-14

Read and Skip MUST be rendered as label-less toggle controls (clickable icons) whose state comes from the chapter flags and whose click persists through POST /chapter/flags and POST /chapter/<id>/skip. A row awaiting a response MUST disable both toggles.

#### Scenario: toggle read

- **WHEN** the user clicks the Read toggle of an unread chapter
- **THEN** the flags payload marks the chapter done and the Read toggle renders checked

#### Scenario: toggle skip

- **WHEN** the user clicks the Skip toggle
- **THEN** the skip request sets skip=true and the Skip toggle renders checked

### Requirement: REQ-DGUI-15

The chapter table MUST have exactly the columns `#`, `Title`, `Date`, `Pages`, `Cached`, `Read`, `Skip`, `CBZ`. There MUST NOT be a Status column: read state is carried only by the Read toggle, and pages read against total (`read/total`) and pages cached stay distinct numeric columns that never embed the status text.

#### Scenario: partially read chapter

- **WHEN** a chapter has read=8, total=56, cached=18
- **THEN** Pages shows 8/56, Cached shows 18, and the Read toggle is the only read-state signal

#### Scenario: column order

- **WHEN** the user opens the Detail chapter table
- **THEN** the headers read #, Title, Date, Pages, Cached, Read, Skip, CBZ

### Requirement: REQ-DGUI-16

Each chapter row MUST offer a CBZ export that requests GET /export/cbz with slug `<manga-slug>/chNNN` (zero-padded chapter dir, the same sub-slug the Web button uses), writes `<manga-slug>-chNNN.cbz` to the export directory and reports the byte size and path. The control MUST be disabled with an explanatory tooltip until the chapter is fully cached (cached >= total and total > 0).

#### Scenario: fully cached chapter

- **WHEN** the user activates the row CBZ control for a chapter with cached=total=25
- **THEN** the downloaded archive holds that chapter's pages in reading order and the status line names the written file

#### Scenario: partially cached chapter

- **WHEN** the user hovers the row CBZ control for a chapter with cached=18, total=56
- **THEN** the control is disabled and the tooltip reads `Chapter not fully cached yet`

