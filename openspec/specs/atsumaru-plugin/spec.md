# atsumaru-plugin Specification

## Requirements


### Requirement: REQ-ATSUMARU-1

The Atsumaru plugin SHALL query Typesense with the site's own search contract: query_by=title,englishTitle,otherNames,authors,acronyms with matching query_by_weights, num_typos and prefix arrays, and a base filter_by of views:>0 && hidden:!=true that genre filters extend.

#### Scenario: acronym query

- **WHEN** search is called with title=opm
- **THEN** 9 hits come back with ONE-PUNCH MAN first

#### Scenario: plain query unchanged

- **WHEN** search is called with title=one piece
- **THEN** 51 hits, ONE PIECE first, cover absolute on cdn.atsu.moe

#### Scenario: genre filter composes

- **WHEN** search is called with tags=Horror
- **THEN** the base filter and genreIds travel in one filter_by and 1879 hits return

#### Scenario: empty query

- **WHEN** search is called with no title
- **THEN** q=* returns 41104 docs

### Requirement: REQ-ATSUMARU-2

The Atsumaru plugin detail SHALL split mangaPage.authors[] by its type tag into authors and artists, defaulting an untyped entry to author.

#### Scenario: both credits tagged

- **WHEN** detail is called for sVC2A
- **THEN** authors and artists each carry Eiichirou Oda once

#### Scenario: mixed credits

- **WHEN** detail is called for BoLR
- **THEN** authors carry A-Hi Yu and artists carry Hotshoe

#### Scenario: untyped entry

- **WHEN** an author entry carries no type
- **THEN** the name lands in authors

### Requirement: REQ-ATSUMARU-3

The Atsumaru plugin detail SHALL report release_at from mangaPage.released converted from epoch milliseconds, and 0 when the site leaves it null.

#### Scenario: released present

- **WHEN** detail is called for sVC2A
- **THEN** release_at is 852076800

#### Scenario: released null

- **WHEN** the payload has released null
- **THEN** release_at is 0