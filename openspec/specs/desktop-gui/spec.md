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

The desktop GUI MUST expose the migrate flow for the title currently open in Detail, via a modal opened from the Detail action bar and the existing daemon /api/migrate endpoint. Migrate MUST NOT be a top-level sidebar view. Enrichment MUST NOT be a top-level sidebar view either: per-title enrichment stays reachable from the Detail view (Alt Detail / Alt Cover candidates, apply, reset).

#### Scenario: Migrate in the desktop GUI

- **WHEN** The user opens the migrate action for a title in Detail and picks a target plugin and slug
- **THEN** The modal posts the migration, refreshes the library, and reports the outcome

#### Scenario: Migrate is not a sidebar entry

- **WHEN** The user opens the desktop sidebar
- **THEN** No Migrate entry is listed; migration is reached from the Detail action bar

#### Scenario: Migrate needs a saved title

- **WHEN** The open title is not in the library
- **THEN** The migrate action is disabled and its tooltip says the title must be saved first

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

### Requirement: REQ-DGUI-12

The Detail view MUST render the manga title exactly once, in the metadata card. Its action bar MUST present every per-title action as an icon-only button whose full label is the hover tooltip, matching the Web detail's icon actions: refresh, export CBZ, clear this title's image cache, migrate, remove (after a separator), and on the read row start/continue reading, mark all read, clear read, pin, dim cover, alt detail and alt cover. A disabled action's tooltip MUST state why it is unavailable.

#### Scenario: Title is rendered once

- **WHEN** The user opens a title whose name is long enough to wrap
- **THEN** The name appears only in the metadata card and no header copy overlaps the action buttons

#### Scenario: Icon actions carry the full text

- **WHEN** The user hovers an action icon
- **THEN** A tooltip shows the action's full description

#### Scenario: Disabled icons explain themselves

- **WHEN** The user hovers an action that is disabled for the current title
- **THEN** The tooltip says why, for example that the title must be saved to the library first

#### Scenario: Remove stays separated from the safe actions

- **WHEN** The action bar is rendered
- **THEN** A separator sits between the migrate icon and the destructive remove icon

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

### Requirement: REQ-DGUI-14

The desktop reader MUST announce the end of a chapter: on the last page of a chapter it MUST draw an end-of-chapter hint, and stepping forward from there MUST move to the next chapter when one exists or, on the last chapter, show an end-of-title notice offering a way back to Detail.

#### Scenario: Last page hints the end

- **WHEN** the user opens the last page of a chapter with a next chapter
- **THEN** an end-of-chapter hint is drawn and Next Chapter is available

#### Scenario: Last chapter ends the title

- **WHEN** the user steps past the last page of the last chapter
- **THEN** an end-of-title notice appears with a Back to Detail action

### Requirement: REQ-DGUI-15

The desktop reader MUST treat the stored page as the first page of the visible view in every mode, so resuming a spread reopens the pair that contains the stored page and resuming webtoon starts at the stored row.

#### Scenario: Resume inside a pair

- **WHEN** a title was saved on page 4 in spread-h
- **THEN** reopening it shows the pair starting at page 4 and the label reads p 4-5