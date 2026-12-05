# ui-action-feedback Specification

## Purpose
Defines one transient feedback contract for every user-initiated operation in the web UI, so success, failure and pending states are always visible.

## Requirements

### Requirement: Transient action feedback

Every user-initiated operation that calls the server SHALL emit exactly one transient
toast reporting success or failure. The host SHALL expose `toast(kind, message)` with
`kind` in `success`, `error`, `info`, auto-dismiss after 5 seconds (8 for errors), and
a maximum of 4 simultaneous toasts. Local-only state changes SHALL NOT emit toasts.

#### Scenario: Successful update
- **WHEN** a user clicks Update on a manga detail page and `/api/refresh` returns `ok: true`
- **THEN** an emerald success toast appears and the previous error line is cleared

#### Scenario: Failed update
- **WHEN** `/api/refresh` returns `ok: false` with an error string
- **THEN** a red error toast containing that string appears and the button re-enables

#### Scenario: Local filter toggle
- **WHEN** a user toggles a grid filter
- **THEN** the filter's active state changes and no toast is shown

### Requirement: Pending and result indicators

Every wired button SHALL show its existing busy state while a request is in flight
(the per-page `refreshing` / `libraryBusy` / `enrichBusy` flags and `…` labels), SHALL
be disabled while pending where a flag exists, and SHALL receive a result LED flashed
on the clicked button for 3 seconds by the toast helper. A thrown exception SHALL be
converted to an error toast rather than an unhandled rejection.

#### Scenario: Pending state
- **WHEN** a save request is in flight
- **THEN** the page's existing busy flag/label keeps the button disabled or shows `…`

#### Scenario: Exception during request
- **WHEN** `fetch` throws (network failure)
- **THEN** an error toast appears, the LED turns red for 3 seconds, and the button is re-enabled

### Requirement: Shared implementation surface

The feedback primitive SHALL be defined once in a shared mustache partial included by
both the common page shell and the reader page shell. No new JavaScript dependency,
static route, or server response field SHALL be introduced.

#### Scenario: Partial reused
- **WHEN** any page that includes the common shell or the reader shell calls `toast('success', 'done')`
- **THEN** the same toast host and styling are used

#### Scenario: No server change
- **WHEN** a wired handler receives `{ok: false, error: 'x'}`
- **THEN** the UI reports it without any new response field from the server


### Requirement: REQ-UI-FEEDBACK-1

The shared feedback partial SHALL expose one loading overlay (`window.busyOverlay(on)`) that counts concurrent callers, appears only after 120 ms of pending work, and covers htmx requests plus Alpine fetches without a new dependency or server field.

#### Scenario: overlapping requests

- **WHEN** a grid refresh and a detail fetch overlap
- **THEN** the overlay stays visible until the last one finishes

#### Scenario: cached hit does not blink

- **WHEN** a request completes in under 120 ms
- **THEN** no overlay is shown

#### Scenario: htmx swap covered

- **WHEN** a plugin switch triggers an htmx grid request
- **THEN** the overlay is up while the request is in flight and gone after the swap

### Requirement: REQ-UI-FEEDBACK-2

Every server-rendered page that includes the common shell SHALL show the loading overlay from parse time until the `load` event, except `/read/`, which SHALL use the reader's own spinner instead.

#### Scenario: library first paint

- **WHEN** the library page is opened on a cold cache
- **THEN** the overlay is visible while covers decode and disappears on load

#### Scenario: reader excluded

- **WHEN** `/read/<plugin>/<slug>` is opened
- **THEN** no full-page overlay is rendered and the reader pager spinner shows instead

### Requirement: REQ-UI-FEEDBACK-3

The reader SHALL show a centered spinner in paged and spread modes until every image of the current view has fired `load` or `error`, and SHALL reset that per-chapter state on chapter change; webtoon mode SHALL NOT show it.

#### Scenario: cold chapter

- **WHEN** a chapter is opened and its first view images are still downloading
- **THEN** the spinner is visible over the page area and disappears once the view decodes

#### Scenario: chapter switch

- **WHEN** the user moves to another chapter
- **THEN** the loaded-URL list is cleared so the spinner returns for the new pages

#### Scenario: webtoon mode

- **WHEN** the reader is in webtoon mode
- **THEN** the spinner stays hidden

### Requirement: REQ-UI-FEEDBACK-4

Chrome drawn over page art SHALL NOT rely on opacity for legibility: the reader page indicator SHALL be a solid black rounded pill with a visible border and light text, and the library cover badges (plugin name/logo, status) SHALL use at least `bg-black/75`.

#### Scenario: reader indicator over white page

- **WHEN** the nav bars are hidden and the current page is mostly white
- **THEN** the `p N / M` pill is readable with opaque background, border and light text

#### Scenario: library badge over bright cover

- **WHEN** a cover with a bright top-left corner is rendered
- **THEN** the plugin badge and status badge remain readable at `bg-black/75`