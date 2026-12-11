# mangahub-family Specification

## Requirements


### Requirement: REQ-MANGAHUB-1

Each shipped MangaHub-family plugin SHALL be manifest-only over the shared plugins_dev/lib/mangahub.lua engine, pinning source_id and the site's graphql endpoint; no per-site engine copy.

#### Scenario: manifest-only site

- **WHEN** a family member's main.json declares source_id mf01 and api https://mangafox.fun/graphql
- **THEN** its main.lua is a single require("mangahub") and the lib answers with that source id

#### Scenario: source id reaches the query

- **WHEN** search is called on mangafoxfun
- **THEN** the GraphQL request carries search(x: mf01, ...)

### Requirement: REQ-MANGAHUB-2

search SHALL request a 30-row GraphQL page at offset (page-1)*30 and slice the host window locally, returning items with id, name and an absolute thumb-cdn cover.

#### Scenario: pager is real

- **WHEN** search for solo leveling on mangaonlinefun
- **THEN** total=201 and pages=7 come back

#### Scenario: cover is absolute

- **WHEN** a row's image is mh/solo-leveling.jpg
- **THEN** the item cover is https://thumb.mghcdn.com/mh/solo-leveling.jpg

### Requirement: REQ-MANGAHUB-3

detail SHALL answer name, cover, canonical status, comma-split genres as tags, author/artist as single-element credit lists, description and url from the manga GraphQL object.

#### Scenario: genres split into tags

- **WHEN** detail of solo-leveling_102
- **THEN** 14 tags are returned

#### Scenario: status normalised

- **WHEN** the API says completed
- **THEN** status is Completed

### Requirement: REQ-MANGAHUB-4

chapters SHALL mint `<slug>:chapter-<n>` keys with integral numbers (never a float tail), default an empty title to Chapter <n>, and return the list ascending by number.

#### Scenario: no float ids

- **WHEN** the API returns number 1.0
- **THEN** the chapter id ends chapter-1, not chapter-1.0

#### Scenario: legacy id repaired

- **WHEN** pages is called with a stored id ending chapter-1.0
- **THEN** the GraphQL number argument is 1

### Requirement: REQ-MANGAHUB-5

pages SHALL split the chapter key on the first colon, request the chapter's page blob, and expand {p,i[]} into absolute imgx-cdn urls; a refusal (rate limit / expired key) SHALL fail loudly rather than return an empty list.

#### Scenario: pages expand

- **WHEN** the blob is {p:"solo-leveling/0/", i:["1.jpg",...]}
- **THEN** the first page is https://imgx.mghcdn.com/solo-leveling/0/1.jpg

#### Scenario: refusal fails loudly

- **WHEN** the GraphQL answer carries a rate-limit error
- **THEN** ok=false with upstream_auth_failed

### Requirement: REQ-MANGAHUB-6

genres SHALL read the GraphQL `genres` vocabulary once per VM and cache both display names and the name->slug map used by search filters.

#### Scenario: vocabulary

- **WHEN** genres is called on any member
- **THEN** 148 chip names come back sorted

#### Scenario: filter maps back

- **WHEN** search carries tags=["Action"]
- **THEN** the genre argument is the Action slug

### Requirement: REQ-MANGAHUB-7

A family member whose upstream GraphQL is broken SHALL NOT ship: mangahere.onl, mangareader.site and mangapanda.onl answer an internal SQL error for every query.

#### Scenario: broken upstream excluded

- **WHEN** the probe asks mangahere.onl for search rows
- **THEN** the answer is a GraphQL error, so no plugin directory is added

### Requirement: REQ-MANGAHUB-8

The chapter-key round-trip SHALL be covered by a hermetic test_plugin case: integral formatting, legacy .0 repair, dotted tails (200.5) preserved and malformed ids rejected.

#### Scenario: round trip

- **WHEN** chapters_of mints an id and split_id reads it
- **THEN** slug and integer number come back unchanged

#### Scenario: malformed id

- **WHEN** split_id gets no colon
- **THEN** data is null