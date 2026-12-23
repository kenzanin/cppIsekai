# plugin Specification

## Requirements


### Requirement: REQ-PLUGIN-1

A page URL may carry a `#ref=<url>` fragment that overrides the Referer for that single image fetch.

#### Scenario: ref fragment overrides the manifest referer

- **WHEN** a page url ends in `#ref=https://comick.art/comic/x`
- **THEN** the image fetch sends that Referer and the wire url has no fragment

#### Scenario: fragment keeps the file extension

- **WHEN** the cache derives an extension from a url carrying `#ref=` or `#bytes=`
- **THEN** the extension comes from the path, not the fragment

### Requirement: REQ-PLUGIN-2

godacomic pages() re-resolves a release on comick.art when the release's chapt.top mirror answers nothing.

#### Scenario: live mirror is used as-is

- **WHEN** the first page url answers 200/206 to a Range probe
- **THEN** the mirror urls are returned unchanged

#### Scenario: dead mirror falls back to comick

- **WHEN** the probe fails and the chapter store has a slug|number for the id
- **THEN** the ordered comick image list is returned, each url carrying `#ref=`

#### Scenario: dead mirror without a map entry

- **WHEN** the probe fails and no slug|number is stored
- **THEN** the mirror urls are still returned so the host can retry

### Requirement: REQ-PLUG-AQUAMANGA

Aquamanga plugin is functional.

#### Scenario: aquamanga search and detail

- **WHEN** user searches on aquamanga
- **THEN** returns valid title metadata and chapter list

### Requirement: REQ-PLUG-MANHUAPLUS

ManhuaPlus plugin is functional.

#### Scenario: manhuaplus search and detail

- **WHEN** user searches on manhuaplus
- **THEN** returns valid title metadata and chapter list

### Requirement: REQ-PLUG-MANHUAUS

ManhuaUs plugin is functional.

#### Scenario: manhuaus search and detail

- **WHEN** user searches on manhuaus
- **THEN** returns valid title metadata and chapter list

### Requirement: REQ-PLUGIN-3

A disabled plugin SHALL keep serving local data (library, saved detail, stored chapters, stored pages, cached images) while any operation requiring the website returns ok:false with error plugin disabled (no new connection) immediately and makes no connection.

#### Scenario: disabled plugin library stays visible

- **WHEN** the plugin is disabled and GET /api/library is called
- **THEN** the plugin's saved titles still appear with 200

#### Scenario: disabled plugin cached pages serve

- **WHEN** a chapter with stored chapter_pages rows is requested
- **THEN** 200 returns the stored page list

#### Scenario: disabled plugin uncached pages refuse

- **WHEN** a chapter with no stored page rows is requested
- **THEN** 404 with error plugin disabled (no new connection) in milliseconds

#### Scenario: disabled plugin search refuses

- **WHEN** the plugin search endpoint is called
- **THEN** ok:false with error plugin disabled (no new connection)

#### Scenario: disabled plugin image cache hit serves miss refuses

- **WHEN** GET /cache/img requests a cached image or an uncached image
- **THEN** cached returns 200 bytes from disk uncached returns 404 without fetching