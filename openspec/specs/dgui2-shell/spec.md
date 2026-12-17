# dgui2-shell Specification

## Requirements


### Requirement: REQ-DGUI2-1

The FLTK desktop shell MUST live under src/dgui2 and build as the opt-in xmake target cppIsekai-dgui2 without changing the default headless build.

#### Scenario: Opt-in target builds

- **WHEN** xmake build cppIsekai-dgui2 runs
- **THEN** build/linux/x86_64/release/cppIsekai-dgui2 exists and xmake -y still builds only the headless targets

#### Scenario: Zero-warning gate

- **WHEN** the target compiles
- **THEN** no new warnings under -Wall -Wextra

### Requirement: REQ-DGUI2-2

The library screen MUST keep dgui's layout: a 220px sidebar (navigation rows, library summary rows, plugin navigator, daemon footer) beside a content area with the library toolbar, grid and pagination.

#### Scenario: Sidebar sections

- **WHEN** the daemon is online and the library is non-empty
- **THEN** the sidebar shows the six navigation entries, the library summary (titles, duplicates, pinned/done/unread), one row per plugin with its title count, and the daemon status footer

#### Scenario: Offline footer

- **WHEN** GET /api/library fails to connect
- **THEN** the footer reads Daemon: Offline with the base URL and the grid shows the error text

### Requirement: REQ-DGUI2-3

The library view MUST share dgui's filter, sort and paging semantics: text match over title and plugin, plugin filter, sort key with direction, tri-state badge filters, duplicate filter and pages sized by the grid columns.

#### Scenario: Plugin navigation filters the grid

- **WHEN** a plugin row is clicked in the sidebar
- **THEN** only titles of that plugin remain and the row is marked active

#### Scenario: Badge chips cycle

- **WHEN** a badge chip is clicked
- **THEN** it cycles off -> show -> hide -> off and the row set follows

#### Scenario: Sort and direction

- **WHEN** a sort key is picked or direction toggled
- **THEN** rows reorder by the shared library_less comparator

#### Scenario: Paging follows columns

- **WHEN** the window is resized narrower
- **THEN** the column count drops and the page count follows cols * 5 rows per page

### Requirement: REQ-DGUI2-4

The grid MUST draw cards with the same information as dgui: cover (or No Cover placeholder), one-line clipped title, plugin label, read/total progress tinted when done, and the PIN/NEW/DONE/DUP chips that are true.

#### Scenario: Progress tint

- **WHEN** a title is done
- **THEN** its progress text is emerald instead of dim

#### Scenario: Chips only when true

- **WHEN** a title is pinned, new, done or duplicated
- **THEN** only those chips appear on the card

### Requirement: REQ-DGUI2-5

Covers MUST be fetched from the daemon's /cache/img path in the background and decoded into FLTK images without blocking the event loop.

#### Scenario: Cover appears late

- **WHEN** the library loads
- **THEN** cards draw first with the placeholder and swap in the cover when its worker finishes

#### Scenario: Undecodable cover

- **WHEN** the daemon answers 404 or the bytes do not decode
- **THEN** the card keeps the No Cover placeholder and the request is not retried every frame

### Requirement: REQ-DGUI2-6

The library model MUST be the same pure logic dgui uses (library_matches, library_less, library_page_count, library_summary) so both UIs cannot drift.

#### Scenario: Shared predicate

- **WHEN** the same items and filter are applied in dgui and dgui2
- **THEN** both produce the same visible row set in the same order