## ADDED Requirements

### Requirement: REQ-DGUI-06

The desktop reader top bar MUST expose the same control groups as the Web reader, in the same order: reading mode, zoom (out button, preset select with fit W / fit H / 1:1 / custom percentage, in button), direction (ltr/rtl), then the `n / m` page label, the chapter dropdown listing every chapter, and an exit-to-detail button. The mode select MUST only offer modes the renderer can draw.

#### Scenario: Control groups match the Web reader

- **WHEN** The user opens a chapter in the desktop reader
- **THEN** The top bar shows mode, zoom and direction on the left and page label, chapter dropdown and back-to-detail on the right, with the same labels the Web reader uses

#### Scenario: Unsupported mode is not offered

- **WHEN** The mode select is opened
- **THEN** Only paged and spread are listed; selecting one changes how the current page is drawn

#### Scenario: Zoom preset sets the zoom factor

- **WHEN** The user picks fit W, fit H, 1:1 or a custom percentage
- **THEN** The canvas scale matches that choice and the percentage label reflects it

### Requirement: REQ-DGUI-07

The desktop reader bottom bar MUST mirror the Web page bar: the manga title, and page selection rendered as a grid of page buttons when the chapter has 24 pages or fewer, or a page dropdown when it has more. Both controls MUST jump to the selected page and show the current page as selected.

#### Scenario: Small chapter shows a page grid

- **WHEN** A chapter with 24 or fewer pages is open
- **THEN** Every page number is a button and the current page is highlighted

#### Scenario: Large chapter shows a page dropdown

- **WHEN** A chapter with more than 24 pages is open
- **THEN** A page dropdown lists `p n / m` entries and selecting one jumps to that page

### Requirement: REQ-DGUI-08

The desktop reader MUST offer pointer navigation equivalent to the Web tap zones: clicking the left third of the page area steps back one page (or forward when direction is rtl), clicking the right third steps forward (back when rtl), and clicking the centre third toggles the reader chrome. While the chrome is hidden, a non-interactive page indicator pill MUST show the current position.

#### Scenario: Edge click pages

- **WHEN** The user clicks the right third of the page canvas in ltr direction
- **THEN** The reader advances one page and the position payload records the new page

#### Scenario: Centre click hides chrome

- **WHEN** The user clicks the centre third of the page canvas
- **THEN** The toolbars hide and the page indicator pill appears; clicking the centre again restores the toolbars

### Requirement: REQ-DGUI-09

The desktop reader keyboard map MUST match the Web reader: ArrowRight/ArrowLeft step pages by direction, Space pages forward and Shift+Space back, PageDown/PageUp step pages, Home/End jump to the first/last page, +/- change zoom, 0 resets to 100%, and Escape leaves the reader.

#### Scenario: Home and End jump to the chapter bounds

- **WHEN** The user presses Home then End
- **THEN** The reader shows page 1 and then the last page of the chapter

#### Scenario: Zoom keys match the Web reader

- **WHEN** The user presses +, - and 0
- **THEN** Zoom increases, decreases and returns to 100% in the same steps as the Web reader

### Requirement: REQ-DGUI-10

The desktop reader MUST restore mode, direction and zoom from the `/api/position` record of the opened title and MUST write them back with the position save, so a Desktop and a Web session of the same title share one reading configuration.

#### Scenario: Preferences survive a restart

- **WHEN** The user sets rtl, fit H, and 100% zoom, closes the GUI, and reopens the same chapter
- **THEN** The reader opens with rtl, fit H and 100% zoom already active

#### Scenario: Preferences are shared with the Web reader

- **WHEN** The Web reader sets mode to spread for a title
- **THEN** Opening that title in the desktop reader starts in spread mode

### Requirement: REQ-DGUI-11

The library grid MUST NOT render per-card action buttons; clicking a card's cover MUST open the reader at the saved position (or at the highest-numbered chapter when the title has no position), and clicking the card title MUST open the Detail view. Pin and Unpin MUST live in the Detail view and be available only for titles already saved to the library.

#### Scenario: Cover opens the reader

- **WHEN** The user clicks the cover of a title with a saved position
- **THEN** The reader opens that title at the stored chapter and page

#### Scenario: Unread title starts at its latest chapter

- **WHEN** The user clicks the cover of a title with no reading position
- **THEN** The reader opens the highest-numbered chapter

#### Scenario: Detail carries the pin toggle

- **WHEN** The user opens a saved title in Detail
- **THEN** A Pin/Unpin button reflects the stored pin bit and toggles it through /api/library/pin

