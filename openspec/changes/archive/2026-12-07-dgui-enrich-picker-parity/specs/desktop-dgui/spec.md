## ADDED Requirements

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

## MODIFIED Requirements

### Requirement: REQ-DGUI-23

The Alt-cover picker MUST list the website's own cover as the SRC grid and keep candidate covers grouped per source, because each source's images need that source's referer.

#### Scenario: Website cover offered

- **WHEN** the user opens Alt cover
- **THEN** the SRC grid shows the site's own cover and clicking it stores it as chosen.cover

#### Scenario: Per-source grids

- **WHEN** both enrichment sources return covers
- **THEN** each source's covers render in its own grid requested with that source's plugin id

