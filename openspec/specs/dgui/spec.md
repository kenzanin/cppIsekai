# dgui Specification

## Requirements


### Requirement: REQ-DGUI-32

A finished migration must drop the pending source: after the replacement succeeds, migrating() is false so the Search banner disappears and Detail offers the exchange control again.

#### Scenario: successful migrate drops the pending source

- **WHEN** POST /api/migrate returns ok and the render thread applies the result
- **THEN** state.migrating() is false, the Search banner is gone, and a new migration can be started for another title

#### Scenario: a failed migrate keeps the pending source

- **WHEN** POST /api/migrate returns an error
- **THEN** the pending source stays so the user can retry with another candidate

### Requirement: REQ-DGUI-33

The Search page pages through plugin results: when the plugin reports more hits than the cards shown, a Load more control fetches the next page and appends it instead of ending the result set at page 1.

#### Scenario: a paged query appends the next page

- **WHEN** a search returns 20 items with total 922 and the user clicks Load more
- **THEN** the next page is requested with page=2 and its items are appended after the existing 20, so the grid shows 40 cards

#### Scenario: the control disappears on the last page

- **WHEN** the items shown reach the reported total
- **THEN** no Load more control is drawn

#### Scenario: a new search restarts at page 1

- **WHEN** the user searches again or switches plugin
- **THEN** the results are replaced with page 1 of the new query and the paging cursor resets

### Requirement: REQ-DGUI-34

The reader canvas offers a visible, clickable way back to the Detail page once the reader steps past the last page of the last chapter, independent of the chrome bar. A chapter end that has a next chapter does not draw the canvas exit: the chrome Next Chapter control covers that step.

#### Scenario: the finished title shows the exit

- **WHEN** the reader steps past the last page of the last chapter and the finished-title overlay is shown
- **THEN** a Back to Detail pill is drawn over the canvas bottom-right and clicking it returns to Detail for the same title

#### Scenario: a chapter end with a next chapter shows no exit

- **WHEN** the visible screen ends a chapter that has a following chapter
- **THEN** no canvas pill is drawn and the chrome Next Chapter control carries the step

#### Scenario: a mid-chapter page shows no exit

- **WHEN** the visible screen is not the end of the title
- **THEN** no pill is drawn and the canvas keeps its tap zones unchanged

#### Scenario: the exit works while chrome is hidden

- **WHEN** the user hid the chrome bar and reaches the end of the title
- **THEN** the pill is still drawn and still clickable
### Requirement: REQ-DGUI-35

The Settings knob form fills the content area instead of reserving an empty footer band at the bottom.

#### Scenario: the form reaches the bottom edge

- **WHEN** the Settings page is rendered
- **THEN** the knob child is sized to the remaining height and no blank band is left below it

### Requirement: REQ-DGUI-36

The Detail chapter table keeps its per-chapter cached counters live while the prefetch worker is filling them: while Detail is the active view, the counters are re-read from /chapter/state on a bounded interval instead of only once after a reader position save.

#### Scenario: counters follow the prefetch spill

- **WHEN** the reader sits on the last page of chapter N, the prefetch window spills into chapter N+1, and the user returns to Detail
- **THEN** the cached counter for chapter N+1 advances as its files land, without any further user action

#### Scenario: polling stops when Detail is not the active view

- **WHEN** the user navigates to Library, Search, or Reader
- **THEN** no /chapter/state poll is issued from Detail

#### Scenario: polling stops once the counters settle

- **WHEN** the counters have not moved for the whole grace window
- **THEN** the poll disarms and the loop goes back to sleeping on glfwWaitEvents

#### Scenario: a failed poll keeps the last known counters

- **WHEN** the poll request fails or the daemon is unreachable
- **THEN** the table keeps the counters it already has and shows no error banner

#### Scenario: polling does not disturb row controls

- **WHEN** a poll lands while a skip or read toggle is pending
- **THEN** the pending toggle keeps its state and the polled counters merge without clearing it

### Requirement: REQ-DGUI-37

The desktop GUI recovers from a daemon restart without a relaunch: it probes GET /health from the main loop, reports the real liveness in the sidebar, and reloads the visible page once the daemon is back.

#### Scenario: a failed request starts the reconnect loop

- **WHEN** a view request fails with status 0
- **THEN** the daemon reads as offline and the loop probes /health every 2s instead of sleeping on events

#### Scenario: a probe flips the daemon back online

- **WHEN** /health answers 200 with ok:true while the daemon was offline
- **THEN** the status line reads Online, every view drops its loaded latch, and failed textures are retried so the visible page refetches

#### Scenario: the online status does not lie

- **WHEN** the daemon dies while the user is idle on a loaded page
- **THEN** the periodic probe reports it offline within the 15s cadence

#### Scenario: the Reconnect button probes on demand

- **WHEN** the user clicks Reconnect in the sidebar footer
- **THEN** a GET /health is issued immediately and the status line updates without waiting for the timer

#### Scenario: plugin labels fill in after an offline launch

- **WHEN** the daemon was unreachable at launch and the first probe succeeds
- **THEN** plugin names are fetched so the sidebar and cards stop showing raw slugs

### Requirement: REQ-DGUI-38

Shared GUI hand-off state is thread-safe: the plugin label map is guarded by a mutex and the redraw request is atomic, because both are written on the BackgroundWorker thread and read on the render thread.

#### Scenario: a resync fills plugin labels while a frame renders

- **WHEN** the resync fetch on the worker thread stores plugin names while the render thread labels a sidebar row
- **THEN** the store and the lookup are serialised by the map's mutex, so no insert can race a find

#### Scenario: a worker asks for a redraw

- **WHEN** an admin view task on the worker thread sets request_redraw
- **THEN** the render thread observes it atomically and posts exactly one extra frame

### Requirement: REQ-DGUI-39

The Plugins view SHALL provide a text filter that fuzzy-matches plugin name and key case-insensitively as a subsequence, ranks matching rows by match tightness, and hides non-matching rows.

#### Scenario: fuzzy filter ranks and hides

- **WHEN** the user types e.g. mgafire into the plugins filter box
- **THEN** rows whose name or key fuzzy-match are shown ranked by match tightness (substring before wider spread), non-matching rows are hidden, and an empty box shows every row

### Requirement: REQ-DGUI-40

The DGUI library and search cards SHALL render the title as a single clipped line (trailing "..", full text in the hover tooltip) instead of a nested scrollable child, and SHALL clip the plugin label so it never overlaps the right-aligned progress text.

#### Scenario: overflowing title

- **WHEN** a library or search card title is wider than the card
- **THEN** the card shows one clipped line ending in ".." and the full title on hover

#### Scenario: short title

- **WHEN** a title fits the card width
- **THEN** the card shows it unchanged

#### Scenario: multibyte title

- **WHEN** the title carries Japanese or Arabic script
- **THEN** the clip lands on a codepoint boundary so no glyph is split into mojibake

#### Scenario: plugin label next to progress

- **WHEN** the plugin display name is wider than the space left by the right-aligned progress
- **THEN** the label is clipped so the two never overlap

### Requirement: REQ-DGUI-41

The DGUI font chain SHALL merge an Arabic-script face into the same ImFont as the Latin/icons and CJK faces, so a title in Arabic script renders glyphs rather than fallback boxes.

#### Scenario: kurdish title

- **WHEN** a title carries Arabic-script codepoints (U+0600..U+06FF)
- **THEN** the glyphs render from the merged Arabic face instead of fallback boxes

#### Scenario: existing scripts unchanged

- **WHEN** the font chain gains the Arabic merge
- **THEN** ASCII, Font Awesome icons and CJK still resolve from the same single ImFont

### Requirement: REQ-DGUI-42

The DGUI library and search grid cards SHALL be child windows that never consume the mouse wheel, so a wheel over a card scrolls the enclosing grid.

#### Scenario: wheel over a cover

- **WHEN** the pointer rests over a card cover and the user turns the wheel
- **THEN** the enclosing LibraryGridScroll or SearchGridScroll scrolls and the card itself never scrolls

#### Scenario: wheel between cards

- **WHEN** the pointer rests on grid background and the user turns the wheel
- **THEN** the grid scrolls exactly as before

### Requirement: REQ-DGUI-43

The Plugins view SHALL render its filtered plugin rows in two side-by-side Resizable tables that split the ranked row set column-major (first half left, remainder right), each table carrying a leading row-number column (1..n in filtered order), and the Plugin name column SHALL stretch to absorb leftover width so the page no longer collapses to a half-width table.

#### Scenario: two tables split the rows column-major

- **WHEN** the plugins view renders more than one plugin
- **THEN** the first ceil(n/2) ranked rows render in the left table and the rest in the right table with the # sequence continuing across the split

#### Scenario: columns are user-resizable and the page fills the width

- **WHEN** the view renders
- **THEN** the Plugin column absorbs the leftover width, both tables fill the content region edge to edge, and a dragged column width persists for the session

#### Scenario: row numbers follow the filtered order

- **WHEN** a filter is active
- **THEN** the left table starts at 1 and the right table continues the sequence as the fuzzy filter changes the visible set

### Requirement: REQ-DGUI-44

The Plugins view rows SHALL cap over-wide plugin names (REQ-DGUI-40 clip style) with the full name on hover; clicking a name SHALL switch to the Library view filtered by that plugin; clicking a logo SHALL open the plugin website from /api/plugins in the system browser, ignoring non-http(s) URLs.

#### Scenario: long name is capped with a tooltip

- **WHEN** a plugin name is wider than the Plugin column
- **THEN** the name renders capped with trailing dots (clip_text) and the full name appears in a hover tooltip

#### Scenario: short name unchanged

- **WHEN** a plugin name fits the column
- **THEN** the name renders unchanged with no tooltip

#### Scenario: name click opens the library filtered by that plugin

- **WHEN** the user clicks a plugin name
- **THEN** the active view switches to Library with that plugin as the plugin filter

#### Scenario: logo click opens the source website

- **WHEN** the user clicks a plugin logo and the manifest exposes a website
- **THEN** the system browser opens the plugin website URL from /api/plugins via xdg-open

#### Scenario: unsafe website URL is ignored

- **WHEN** the exposed website is not an http(s) URL
- **THEN** the click is ignored

### Requirement: REQ-DGUI-45

The Plugins view row-number cell SHALL be a click target: clicking #N selects the Nth plugin in filtered order as the Search page's plugin and switches to the Search view, without firing a search. Hovering the number SHALL show a hand cursor and a tooltip naming the plugin.

#### Scenario: number click opens search with that plugin

- **WHEN** the user clicks the # cell of a row in the Plugins view
- **THEN** state.active_view becomes Search and the Search plugin combo shows that plugin's name

#### Scenario: no search is fired

- **WHEN** the number click switches to Search
- **THEN** no plugin search request is issued and the previous result set is left as it was

#### Scenario: unknown key falls back

- **WHEN** the selected plugin key is absent from the enabled plugin list
- **THEN** the Search page selects the first enabled plugin instead of rendering an empty combo

#### Scenario: hover affordance

- **WHEN** the pointer is over the # cell
- **THEN** the mouse cursor is a hand and the tooltip names the plugin

### Requirement: REQ-DGUI-46

The Search page MUST supersede an in-flight search when a new query is submitted, and MUST NOT publish a superseded reply.

#### Scenario: rapid queries each reach the daemon

- **WHEN** the user submits dungeon, isekai and hero in quick succession
- **THEN** all three requests reach the plugin and the grid ends on hero's rows

#### Scenario: late reply never overwrites the newest

- **WHEN** an older query answers after a newer one was submitted
- **THEN** the older envelope is discarded and searching stays true until the newest settles

#### Scenario: search affordances stay live

- **WHEN** a search is in flight
- **THEN** Enter and the Search button remain enabled so the newer query is not silently dropped

### Requirement: REQ-DGUI-47

The DGUI shared ImFont SHALL cover Thai codepoints from an installed Noto Sans Thai face, so Thai titles render glyphs instead of fallback boxes.

#### Scenario: thai title glyphs present

- **WHEN** init_style_and_fonts() runs on a host with Noto Sans Thai installed
- **THEN** the single ImFont has glyphs for Thai consonants and vowels (ก, า, ะ, ุ)

### Requirement: REQ-DGUI-48

In the dgui reader canvas, ArrowDown/ArrowUp MUST pan the visible image by 80% of the pane before turning the page: a page turn happens only when the pan is already at the edge (or the page fits). In webtoon mode they MUST scroll the strip instead. Left/Right page turns stay unchanged.

#### Scenario: down pans a tall page

- **WHEN** a fit-width page is taller than the canvas and the user presses ArrowDown
- **THEN** pan.y moves 80% of the canvas height further down (clamped) and the page does not change

#### Scenario: down at the bottom turns the page

- **WHEN** the page is already scrolled to its bottom edge and the user presses ArrowDown
- **THEN** the reader advances one screen

#### Scenario: fits means page directly

- **WHEN** a fit-height page has no vertical overflow and the user presses ArrowUp
- **THEN** the reader goes back one screen

#### Scenario: webtoon scrolls

- **WHEN** mode is webtoon and the user presses ArrowDown
- **THEN** the strip scrolls down and the page number follows the topmost visible row