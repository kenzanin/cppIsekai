## ADDED Requirements

### Requirement: Server-authoritative Library grid query
The home/Library grid SHALL render only one page of saved cards. `GET /` and `GET /library/grid` SHALL render the page from `?page=` via `home_context()`; `GET /library/grid/cards?<query>` SHALL return that page's card fragment with `X-Grid-Total`, `X-Grid-Pages`, `X-Grid-Page` and `X-Grid-Per-Page` headers. A single `saved_list()` read SHALL feed pure core filter/sort/page functions, full-shelf sidebar/stat/chip aggregates, and page-only `title_meta` overlay + cover prefetch.

#### Scenario: Filter and sort semantics match the retired grid
- **WHEN** a query carries `q`, `plugin`, `pin`, `dup`, `f=<kind>:show|hide|off`, `sort`, `dir`, `page` or `perPage`
- **THEN** `q` matches name + alt titles + synopsis case-insensitively, 3-state chips gate `status_flags` bits 0–5 and orphan upstream state, sort keys are `added|title|progress|read|update|dup` with `dir=asc|desc` (`read` defaults desc, others asc, `added` desc tiebreak), and `perPage` is clamped to 1..60 (default 30)

#### Scenario: Large shelf sends one page
- **WHEN** 500 saved entries exist and the Library is opened at `?page=3` with `perPage=30`
- **THEN** the HTML contains at most 30 card `<li>` elements, `X-Grid-Total`-equivalent count is 500, and cover prefetch receives at most 30 URLs

#### Scenario: Filter and sort go to the server
- **WHEN** the user sets `q`, a status filter chip, a sort key or clicks a pager button
- **THEN** the grid requests `/library/grid/cards` with the full query state and replaces `#saved-cards` with the returned fragment, preserving shareable URL state and `localStorage` prefs

#### Scenario: Out-of-range page deep link
- **WHEN** the Library is opened with `?page=999` for a shelf of 500 entries at 30/page
- **THEN** the server clamps to the last page (17) and renders that page

#### Scenario: Orphan chip works on first paint
- **WHEN** the shelf contains an orphan entry
- **THEN** the SSR context sets `has_orphan` and cards carry `data-state` so the orphan chip and badge render without client-side scanning

### Requirement: Detail membership is fetched by pair
`GET /api/library/membership?plugin=&slug=` SHALL return `{ok:true, saved:<bool>, pinned:<bool>}` for the requested pair without reading the whole shelf. The detail page SHALL use this endpoint to initialize its Add-to-library button and pinned state. `GET /api/library` SHALL keep its full-array response contract.

#### Scenario: Detail page loads membership
- **WHEN** a detail page opens for a saved and pinned pair in a 500-entry library
- **THEN** the membership request returns `saved:true, pinned:true` without returning the other 499 rows

## MODIFIED Requirements

### Requirement: Saved entries are listed
`GET /api/library` SHALL return the saved entries (name, cover, plugin, slug, and the stat fields `status, total_ch, read_ch, last_read_at, updated_at, status_flags`) ordered by `added_at` descending. The `has_update` stat field SHALL NOT be returned; the New state is carried by `status_flags` bit0. The home/Library grid SHALL render saved entries as cover cards linking to `/view/manga/<plugin>/<slug>`; an empty library SHALL show the empty state instead of the search-cache grid. In saved mode the grid is **server-paginated** (one page per response, responsive `perPage` 10/20/30) instead of client-paginated; filtering, sorting and pagination SHALL follow the `Server-authoritative Library grid query` requirement. The response SHALL also carry the stored display-detail fields (`authors`, `artists`, `tags`).

`status_flags` SHALL be the single per-manga state integer on `saved_manga`, with this layout:

- **bit0 (1)** — is_new: a refresh observed chapter growth beyond the stored `total_ch`. Cleared by a reader touch (`saved_clear_update`).
- **bit1 (2)** — is_done: `total_ch > 0` and `read_ch >= total_ch`.
- **bit2 (4)** — category *ongoing*: source `status` folds to `"ongoing"`.
- **bit3 (8)** — category *hiatus*: source `status` folds to `"hiatus"`.
- **bit4 (16)** — category *canceled*: source `status` folds to `"canceled"` or `"cancelled"`.
- **bit5 (32)** — category *completed*: source `status` folds to `"completed"`.
- **bit6 (64)** — is_dim: the user toggled dim+blur on this entry.

The source `status` string SHALL still be stored verbatim on the row and remains the display source (detail-page chip); the category bits are its derived, queryable classification. An unrecognized status string sets no category bit and does not error. Every writer of the stat fields SHALL preserve bit6; only the dim toggle sets or clears it.

The grid's "Complete" filter SHALL gate on bit5 (`status_flags & 32`) instead of string-matching the status text. The detail page SHALL render category badges (Ongoing/Hiatus/Canceled/Complete) gated on bits 2–5, alongside the existing New (bit0) and Done (bit1) badges.

#### Scenario: Saved entry appears on home
- **WHEN** a manga is saved and the home page is opened
- **THEN** its cover card appears with its stat fields in the SSR context

#### Scenario: Unsaved entry disappears
- **WHEN** a saved entry is unsaved and the home page reloads
- **THEN** its card is gone

#### Scenario: Library vs search cache
- **WHEN** the `title` search-cache table contains seed rows but nothing is saved
- **THEN** the Library grid renders the empty state, not the search cache

#### Scenario: Saved view ignores search filters (2026-11-10)
- **WHEN** the request carries `?plugin=`, `?q=`, or `?page=` and saved entries exist
- **THEN** the grid renders the saved entries (server-filtered by those same grid params) regardless of search-cache state

#### Scenario: Deep-link plugin filter
- **WHEN** the home page is opened with `?plugin=<id>` and saved entries exist
- **THEN** the server filters the rendered cards to that plugin and the sidebar highlights it

#### Scenario: Category bit matches the source status
- **WHEN** a saved entry's source status is `"Hiatus"` (or any case variant of a known category)
- **THEN** exactly the matching category bit is set in `status_flags` (bit3 for hiatus) and the detail page renders the corresponding badge

#### Scenario: Unknown status sets no category bit
- **WHEN** a saved entry's source status is a string outside the known categories
- **THEN** no category bit is set, the raw status text is still shown on the detail page, and no error occurs

#### Scenario: Complete filter uses the stored bit
- **WHEN** the user activates the "Complete" grid filter
- **THEN** only cards whose `status_flags` has bit5 set are shown (no string comparison of `data-status`)

#### Scenario: Stat writers preserve the dim bit
- **WHEN** a stats refresh or reader rollout updates a dimmed entry
- **THEN** bit6 stays set and the entry remains dimmed

#### Scenario: New state survives without has_update
- **WHEN** `GET /api/library` is called for an entry whose chapter list grew
- **THEN** the response carries `status_flags` with bit0 set and carries no `has_update` field

#### Scenario: Detail fields travel with the listing
- **WHEN** `GET /api/library` returns a saved entry that has stored detail
- **THEN** its `authors`, `artists` and `tags` are present in the same object as its name and cover
