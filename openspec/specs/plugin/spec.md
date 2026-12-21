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