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

The desktop GUI MUST expose the enrichment wizard and the migrate flow, matching the Web UI's capabilities via the existing daemon JSON endpoints.

#### Scenario: Enrichment in the desktop GUI

- **WHEN** The user opens enrichment for a title
- **THEN** The view lists candidates from the daemon, applies a chosen cover/metadata, and resets the choice

#### Scenario: Migrate in the desktop GUI

- **WHEN** The user migrates a title to another plugin
- **THEN** The view posts the migration, refreshes the library, and reports the outcome