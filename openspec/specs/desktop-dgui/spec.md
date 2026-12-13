# desktop-dgui Specification

## Requirements


### Requirement: REQ-DGUI-12

The Detail view MUST expose one primary read action whose label reflects resume state: `Continue Read (Ch. N)` when GET /api/position returns a chapter that maps to a loaded chapter, `Start Read (Ch. N)` otherwise. When there is no stored position the action MUST open the lowest-numbered chapter (the first chapter), matching the Web detail, picked by chapter number rather than by row so the plugin's payload order cannot change the target. The label MUST name the chapter it will open and the button MUST open that chapter.

#### Scenario: position maps to a loaded chapter

- **WHEN** GET /api/position reports ch=10 and chapter 10 is in the chapter list
- **THEN** the label reads `Continue Read (Ch. 10)` and the click opens chapter 10

#### Scenario: no position

- **WHEN** GET /api/position reports no chapter and the list holds chapters 1..22 in any order
- **THEN** the label reads `Start Read (Ch. 1)` and the click opens chapter 1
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

### Requirement: REQ-DGUI-18

The Library toolbar MUST expose the Web grid controls: a text search over title and plugin, an all-plugins selector, seven 3-state badge filters (New, Done, Ongoing, Hiatus, Canceled, Completed, Dup) cycling off -> show -> hide -> off, a sort key selector (added, title, progress, recent read, recent update, dup), a direction toggle, and a Reset action. Any change to the search text, plugin, badge, sort, or direction MUST reset the page to 1.

#### Scenario: badge cycles three states

- **WHEN** the user clicks Done twice
- **THEN** the filter goes show then hide, and a third click returns it to off

#### Scenario: filter change resets pagination

- **WHEN** the user is on page 3 and clicks the New badge
- **THEN** the view shows page 1 of the filtered list

#### Scenario: reset restores web defaults

- **WHEN** the user clicks Reset after filtering
- **THEN** search, plugin, badges, and direction clear and the sort returns to recent read descending

### Requirement: REQ-DGUI-19

The Library section MUST be paginated at columns x 5 entries per page, MUST show a Prev / Next control and a Page N / M label when there is more than one page, and MUST clamp the current page when filtering shrinks the result set.

#### Scenario: page size follows the column count

- **WHEN** the grid lays out 5 columns
- **THEN** one page holds 25 library entries

#### Scenario: clamp after filtering

- **WHEN** the user is on page 4 and a filter leaves 31 entries (2 pages)
- **THEN** the view shows page 2 and the label reads Page 2 / 2

#### Scenario: single page hides the pager

- **WHEN** the filtered Library section has 12 entries
- **THEN** no Prev/Next control is drawn

### Requirement: REQ-DGUI-20

GET /api/library MUST include the row's dup_group so the desktop grid can offer the Dup badge and the Dup sort key.

#### Scenario: duplicate row

- **WHEN** a saved row has dup_group 4
- **THEN** the JSON row carries dup_group 4 and the Dup badge shows it

### Requirement: REQ-DGUI-21

The Detail Alt-detail picker MUST load the scraper's own detail envelope (`GET /plugin/<plugin>/detail?id=<slug>`) as the SRC source ahead of every enrichment source, and MUST render merged per-item candidates: one chip per alt title (main title included, normalized dedupe, main titles first), one synopsis chip per distinct synopsis text, and one toggle chip per author, artist and tag. Each chip MUST carry a source badge (SRC/MD/MU).

#### Scenario: Website values are pickable

- **WHEN** the user opens Alt detail for a saved title
- **THEN** the SRC source's title, alt titles, synopsis, authors, artists and tags appear as chips alongside the enrichment sources' candidates

#### Scenario: Single alt title

- **WHEN** MangaDex returns three alt titles
- **THEN** three separate chips are shown and picking one stores only that title

#### Scenario: Cross-source dedupe

- **WHEN** SRC and MangaDex return the same normalized title or name
- **THEN** one chip is shown, carrying the SRC badge

#### Scenario: Tag toggle

- **WHEN** the user clicks an unselected tag chip
- **THEN** that single tag is added to chosen.tags_add, not the whole source's tag list

### Requirement: REQ-DGUI-22

Clicking an already-selected chip MUST drop that key from the stored `chosen` overlay (restoring the site's own value), and a save MUST NOT close the picker: the window stays open while the detail envelope reloads so the chip highlights reflect the new overlay.

#### Scenario: Deselect restores the site value

- **WHEN** the user clicks the currently chosen title chip
- **THEN** `chosen.title` is removed and the detail page shows the site's own title

#### Scenario: Picker stays open

- **WHEN** the user picks a cover, title or tag
- **THEN** the picker window remains open with the selection highlighted

#### Scenario: Empty toggle drops the key

- **WHEN** the last selected tag is clicked off
- **THEN** `chosen.tags_add` is removed rather than stored as an empty array

### Requirement: REQ-DGUI-23

The Alt-cover picker MUST list the website's own cover as the SRC grid and keep candidate covers grouped per source, because each source's images need that source's referer.

#### Scenario: Website cover offered

- **WHEN** the user opens Alt cover
- **THEN** the SRC grid shows the site's own cover and clicking it stores it as chosen.cover

#### Scenario: Per-source grids

- **WHEN** both enrichment sources return covers
- **THEN** each source's covers render in its own grid requested with that source's plugin id

### Requirement: REQ-DGUI-24

The sidebar SHALL show a library summary (total titles, pinned, duplicates, done, unread) and one row per plugin present in the saved library with its title count, and clicking a summary card or plugin row SHALL drive the library filter.

#### Scenario: summary reflects the saved library

- **WHEN** GET /api/library returns rows
- **THEN** the sidebar shows the row count, pinned count, duplicate-cluster count, done count, unread count, and one row per plugin with its title count

#### Scenario: plugin row filters the grid

- **WHEN** the user clicks a plugin row in the sidebar
- **THEN** the Library page shows only that plugin's titles and the row is highlighted as active

#### Scenario: duplicates card filters clusters

- **WHEN** the user clicks the duplicates card
- **THEN** the grid shows only titles with a duplicate cluster and sorts by cluster

### Requirement: REQ-DGUI-25

The Library page SHALL render every saved title, pinned or not, in one grid ordered by the active sort key only, with pinned titles marked by their PIN chip; the Pinned page SHALL render only pinned titles. Both pages SHALL keep the shared filter/sort toolbar and pagination, and the Library page SHALL page its whole row set so a duplicate cluster is never split across pages.

#### Scenario: library page includes pinned

- **WHEN** the user opens Library with 43 pinned and 367 non-pinned titles
- **THEN** the grid shows all 410 in the active sort order, the pinned ones carrying the PIN chip

#### Scenario: pinned page lists only pinned

- **WHEN** the user opens Pinned
- **THEN** every rendered card is a pinned title and the toolbar filters/sort still apply

#### Scenario: duplicate cluster stays on one page

- **WHEN** a dup cluster has one pinned and one non-pinned member and the Dup filter is on
- **THEN** both members render on the Library page together
### Requirement: REQ-DGUI-26

Every sidebar row SHALL start its icon at the same left x with the label immediately after it, and a row carrying a count SHALL right-align that count inside the row; the active row keeps the emerald bar and tinted background.

#### Scenario: nav rows align

- **WHEN** the sidebar renders Library, Pinned, Search, Plugins, Settings and Logs
- **THEN** each row draws its glyph at the left padding with the label after it, never centered

#### Scenario: summary counts right-aligned

- **WHEN** a summary row carries a count
- **THEN** the count sits at the right edge of the row and the label stays left

### Requirement: REQ-DGUI-27

Plugin navigator rows SHALL use the plugin logo as their icon when the daemon serves a decodable image and the puzzle glyph otherwise, and SHALL NOT schedule a logo fetch for a row outside the visible clip rect.

#### Scenario: logo present

- **WHEN** /plugin/<key>/logo returns a PNG, JPEG or WebP
- **THEN** the row draws that texture in the 16px icon slot

#### Scenario: logo missing or SVG

- **WHEN** the route 404s or returns SVG bytes
- **THEN** the row draws the puzzle glyph and keeps its label

#### Scenario: offscreen rows

- **WHEN** the navigator scrolls a row out of view
- **THEN** no logo fetch is scheduled for that row

### Requirement: REQ-DGUI-28

In the Search view a result card MUST open the Detail page when its cover or its title is clicked, exactly like a Library card, and the Open button MUST remain.

#### Scenario: cover click opens detail

- **WHEN** the user clicks the cover of a search result
- **THEN** Detail opens for that plugin and manga id

#### Scenario: title click opens detail

- **WHEN** the user clicks the title of a search result
- **THEN** Detail opens for that plugin and manga id

### Requirement: REQ-DGUI-29

The Detail view MUST remember the view it was opened from and its back control MUST return there: the label reads `< Search` when opened from Search and `< Library` otherwise.

#### Scenario: opened from search

- **WHEN** Detail was opened from a search result
- **THEN** the back control reads `< Search` and returns to the Search page with its results intact

#### Scenario: opened from library

- **WHEN** Detail was opened from a library card
- **THEN** the back control reads `< Library` and returns to the Library page

### Requirement: REQ-DGUI-30

When the title is not in the library the Detail view MUST offer an Add to Library control that POSTs /api/library with {plugin, slug, name, cover}; on success the page MUST treat the title as saved (pin, dim, migrate and enrich become enabled) and the library grid MUST refresh. Remove and Migrate MUST NOT be shown for an unsaved title.

#### Scenario: add a search result

- **WHEN** the user clicks Add to Library on a title that is not saved
- **THEN** POST /api/library stores the row, the status line reports the add, and the saved-only controls become enabled

#### Scenario: already saved

- **WHEN** the title is already in the library
- **THEN** the Add control is absent and Remove/Migrate are shown instead

### Requirement: REQ-DGUI-05

The desktop GUI MUST expose the migrate flow for the saved title open in Detail: its migrate action MUST open the Search view in migrate mode with the title pre-filled in the query box, so the user searches each enabled plugin for the replacement. Opening a candidate's Detail from that search MUST offer Migrate here in place of Add to Library, which POSTs /api/migrate with the source pair and the candidate pair and, on success, returns to the Library with a refreshed grid. Migrate MUST NOT be a top-level sidebar view. Enrichment MUST NOT be a top-level sidebar view either: per-title enrichment stays reachable from the Detail view (Alt Detail / Alt Cover candidates, apply, reset).

#### Scenario: migrate action opens the prefilled search

- **WHEN** the user clicks the migrate action on a saved title in Detail
- **THEN** the Search view opens in migrate mode with that title already in the query box and a banner naming the entry being replaced

#### Scenario: candidate offers migrate here

- **WHEN** the user opens a search result from the migrate search page
- **THEN** its Detail page shows Migrate here instead of Add to Library

#### Scenario: migration succeeds

- **WHEN** the user clicks Migrate here
- **THEN** POST /api/migrate rekeys the entry, the source title is gone from the library, and the GUI returns to the Library with a refreshed grid

#### Scenario: the source is not its own target

- **WHEN** Detail shows the title being replaced
- **THEN** no Migrate here control is offered for it

#### Scenario: migrate is not a sidebar entry

- **WHEN** the user opens the desktop sidebar
- **THEN** no Migrate entry is listed; migration is reached from the Detail action bar

#### Scenario: enrichment is per-title only

- **WHEN** the user opens the desktop sidebar
- **THEN** no Enrichment entry is listed; enrichment is reached from the Detail view of a title

### Requirement: REQ-DGUI-31

The migrate search page MUST name the saved entry being replaced, MUST offer a cancel control that clears the migration, and MUST NOT offer a Save control on its result cards: a candidate is reached through Open/Migrate here, never added as a second entry. A candidate already in the library MUST NOT offer Migrate here.

#### Scenario: cancel clears the migration

- **WHEN** the user clicks cancel on the migrate banner
- **THEN** the migration state is dropped and the Search view behaves as a plain search again

#### Scenario: no save control while migrating

- **WHEN** the migrate search page draws its result cards
- **THEN** each card offers only Open

#### Scenario: already saved candidate

- **WHEN** a candidate opened from the migrate search page is already in the library
- **THEN** no Migrate here control is offered

### Requirement: REQ-DGUI-32

Every dgui one-shot request latch MUST be cleared when its reply arrives, whether or not the reply's generation is still live, and the view MUST apply the payload only for a live generation.

#### Scenario: stale reply frees the latch

- **WHEN** a position save is in flight and the reader switches chapter before the reply lands
- **THEN** the reply is discarded but saving_ is clear, so the next page turn posts again

#### Scenario: read mark flips after the fix

- **WHEN** the reader pages to the last page of a chapter
- **THEN** the position POST runs, chapter_read_max_bump reaches the page count and the chapter flips to read

#### Scenario: detail buttons stay live

- **WHEN** a pin or refresh reply lands after the detail generation moved on
- **THEN** the pending flag is clear and the button is usable again

### Requirement: REQ-DGUI-35

The reader canvas MUST keep its mouse navigation live while the visible page image has failed: a tap in the left/right zone turns the page and a tap in the centre zone toggles the chrome, exactly as when the image renders. A failed page MUST NOT leave the reader with no mouse affordance.

#### Scenario: tap turns the page on a failed image

- **WHEN** the visible page image failed to load and the user taps the right zone
- **THEN** the reader advances to the next page (or wraps to the next chapter at the chapter end)

#### Scenario: tap reveals the chrome on a failed image

- **WHEN** the chrome is hidden and the visible page image failed to load
- **THEN** a centre tap shows the chrome so the page bar and chapter nav are reachable

### Requirement: REQ-DGUI-36

The Library sidebar plugin navigator SHALL list plugins by owned title count, most titles first, and SHALL break ties on the plugin key so the order stays stable across refreshes.

#### Scenario: biggest library first

- **WHEN** two plugins own 2 and 1 titles and the 1-title plugin appears first in the payload
- **THEN** the 2-title plugin renders above it

#### Scenario: equal counts stay stable

- **WHEN** two plugins own the same number of titles
- **THEN** the plugin keys order them ascending, independent of payload order

### Requirement: REQ-DGUI-46

The dgui Plugins table MUST offer a per-plugin Clean action that clears only that plugin's cached API envelopes.

#### Scenario: clean one plugin

- **WHEN** the operator presses Clean on the xcomic row
- **THEN** dgui POSTs {"plugin":"xcomic"} to /plugins/cache-clear and reports the cleared key

#### Scenario: clean fails

- **WHEN** the daemon answers non-2xx
- **THEN** dgui reports the HTTP status instead of claiming success