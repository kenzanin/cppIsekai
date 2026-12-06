# desktop-gui Specification

## Requirements


### Requirement: REQ-DGUI-01

All desktop GUI sources MUST reside under `src/dgui/` and build as a separate `xmake` target without coupling to `store`, `plugin`, or `reader` internals.

#### Scenario: Isolated build target

- **WHEN** Building `cppIsekai-dgui` with `xmake`
- **THEN** Only `src/dgui/` sources are compiled for the GUI target and the `cppIsekai` daemon target remains unaffected

### Requirement: REQ-DGUI-02

The desktop GUI MUST communicate with the `cppIsekai` daemon exclusively over HTTP/WebSocket endpoints.

#### Scenario: Full Web UI API parity

- **WHEN** The user navigates Library, Search, Manga Detail, Reader, Plugins, Settings, or Logs in `cppIsekai-dgui`
- **THEN** All data and mutations are performed via daemon HTTP/WS endpoints

### Requirement: REQ-DGUI-03

The manga reader view MUST render pages as OpenGL3 textures with zoom, pan, fit modes, chapter switching, and reading position sync.

#### Scenario: Interactive OpenGL reader

- **WHEN** The user opens a chapter in the desktop reader
- **THEN** Pages render via OpenGL3 textures, support zoom/pan/fit modes, and sync reading position back to the daemon

### Requirement: REQ-DGUI-04

The desktop GUI MUST provide view parity with the Web UI for Library, Search, Manga Detail (metadata, chapters, read/skip flags, CBZ export, remove), Plugins, Settings, and Logs. The enrichment wizard and migrate flows are out of scope here and tracked in `desktop-dgui-admin-extras`.

#### Scenario: Web UI parity

- **WHEN** The user switches between views in the desktop navigation bar
- **THEN** Every view listed above is functional; enrichment and migrate are delivered by the follow-up change

### Requirement: REQ-DGUI-05

The desktop GUI MUST expose the migrate flow as a sidebar view via the existing daemon JSON endpoints. Enrichment MUST NOT be a top-level sidebar view: per-title enrichment stays reachable from the Detail view (Alt Detail / Alt Cover candidates, apply, reset).

#### Scenario: Migrate in the desktop GUI

- **WHEN** The user migrates a title to another plugin
- **THEN** The view posts the migration, refreshes the library, and reports the outcome

#### Scenario: Enrichment is per-title only

- **WHEN** The user opens the desktop sidebar
- **THEN** No Enrichment entry is listed; enrichment is reached from the Detail view of a title

#### Scenario: Enrichment endpoints unchanged

- **WHEN** The Detail view requests enrichment candidates or resets a choice
- **THEN** The same /api/enrichment endpoints answer as before
### Requirement: REQ-DGUI-06

The desktop reader top bar MUST expose the same control groups as the Web reader, in the same order: reading mode, zoom (out button, preset select with fit W / fit H / 1:1 / custom percentage, in button), direction (ltr/rtl), then the `n / m` page label, the chapter dropdown listing every chapter, and an exit-to-detail button. The mode select MUST only offer modes the renderer can draw.

#### Scenario: Control groups match the Web reader

- **WHEN** the user opens a chapter in the desktop reader
- **THEN** the top bar shows mode, zoom and direction on the left and page label, chapter dropdown and back-to-detail on the right, with the same labels the Web reader uses

#### Scenario: Unsupported mode is not offered

- **WHEN** the mode select is opened
- **THEN** only paged and spread are listed; selecting one changes how the current page is drawn

#### Scenario: Zoom preset sets the zoom factor

- **WHEN** the user picks fit W, fit H, 1:1 or a custom percentage
- **THEN** the canvas scale matches that choice and the percentage label reflects it

### Requirement: REQ-DGUI-07

The desktop reader bottom bar MUST mirror the Web page bar: the manga title, and page selection rendered as a grid of page buttons when the chapter has 24 pages or fewer, or a page dropdown when it has more. Both controls MUST jump to the selected page and show the current page as selected.

#### Scenario: Small chapter shows a page grid

- **WHEN** a chapter with 24 or fewer pages is open
- **THEN** every page number is a button and the current page is highlighted

#### Scenario: Large chapter shows a page dropdown

- **WHEN** a chapter with more than 24 pages is open
- **THEN** a page dropdown lists p n / m entries and selecting one jumps to that page

### Requirement: REQ-DGUI-08

The desktop reader MUST offer pointer navigation equivalent to the Web tap zones: clicking the left third of the page area steps back one page (or forward when direction is rtl), clicking the right third steps forward (back when rtl), and clicking the centre third toggles the reader chrome. While the chrome is hidden, a non-interactive page indicator pill MUST show the current position.

#### Scenario: Edge click pages

- **WHEN** the user clicks the right third of the page canvas in ltr direction
- **THEN** the reader advances one page and the position payload records the new page

#### Scenario: Centre click hides chrome

- **WHEN** the user clicks the centre third of the page canvas
- **THEN** the toolbars hide and the page indicator pill appears; clicking the centre again restores the toolbars

### Requirement: REQ-DGUI-09

The desktop reader keyboard map MUST match the Web reader: ArrowRight/ArrowLeft step pages by direction, Space pages forward and Shift+Space back, PageDown/PageUp step pages, Home/End jump to the first/last page, +/- change zoom, 0 resets to 100%, and Escape leaves the reader.

#### Scenario: Home and End jump to the chapter bounds

- **WHEN** the user presses Home then End
- **THEN** the reader shows page 1 and then the last page of the chapter

#### Scenario: Zoom keys match the Web reader

- **WHEN** the user presses +, - and 0
- **THEN** zoom increases, decreases and returns to 100% in the same steps as the Web reader

### Requirement: REQ-DGUI-10

The desktop reader MUST restore mode, direction and zoom from the `/api/position` record of the opened title and MUST write them back with the position save, so a Desktop and a Web session of the same title share one reading configuration.

#### Scenario: Preferences survive a restart

- **WHEN** the user sets rtl, fit H, and 100% zoom, closes the GUI, and reopens the same chapter
- **THEN** the reader opens with rtl, fit H and 100% zoom already active

#### Scenario: Preferences are shared with the Web reader

- **WHEN** the Web reader sets mode to spread for a title
- **THEN** opening that title in the desktop reader starts in spread mode

### Requirement: REQ-DGUI-11

The library grid MUST NOT render per-card action buttons; clicking a card's cover and clicking the card title MUST both open the Detail view for that title. Reading is entered from Detail only (the primary read action or a chapter row), so no library click guesses a chapter. Pin and Unpin MUST live in the Detail view and be available only for titles already saved to the library.

#### Scenario: Cover opens the detail view

- **WHEN** the user clicks the cover of a title
- **THEN** the Detail view opens for that title and no reader is opened

#### Scenario: Title opens the detail view

- **WHEN** the user clicks the card title
- **THEN** the Detail view opens for that title, the same as a cover click

#### Scenario: Detail carries the pin toggle

- **WHEN** the user opens a saved title in Detail
- **THEN** a Pin/Unpin button reflects the stored pin bit and toggles it through /api/library/pin