# dehentai-plugin Specification

## Requirements


### Requirement: REQ-DEHENTAI-1

Plugin declares capabilities search, detail, chapters, pages, genres and a JSON envelope handle().

#### Scenario: title search

- **WHEN** handle(method=search, title=elf) is called
- **THEN** items carry id=gid, name, cover (absolute), status unknown, and total is the API count

### Requirement: REQ-DEHENTAI-2

GET /books/<gid> materializes the detail envelope; status is unknown because the site has no status field.

#### Scenario: detail

- **WHEN** handle(method=detail, id=<gid>) fetches /books/<gid>
- **THEN** id, name, cover, tags, release_at, description, authors, url are canonical

### Requirement: REQ-DEHENTAI-3

A book is a one-chapter work: chapters() returns a synthetic chapter keyed by the book gid.

#### Scenario: single chapter

- **WHEN** chapters() is called for a book
- **THEN** one {id=<gid>, number=0, pages=N} row is returned

### Requirement: REQ-DEHENTAI-4

Pages come from the API's host + ordered paths; no page string parsing.

#### Scenario: pages

- **WHEN** pages() calls /books/<gid>/pages and prefixes paths with host
- **THEN** an ordered array of absolute https://media.dehentai.com/... URLs is returned

### Requirement: REQ-DEHENTAI-5

genres() exposes the site's tag vocabulary as string chips.

#### Scenario: genres

- **WHEN** genres() calls /books/tags
- **THEN** a sorted array of tag titles is returned