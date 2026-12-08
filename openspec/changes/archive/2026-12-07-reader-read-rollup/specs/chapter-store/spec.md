## ADDED Requirements

### Requirement: REQ-CHSTORE-11

`Store::chapter_read_max_bump` MUST roll the saved-manga read count up when it flips a chapter's read bit, so a title read entirely in the reader reaches `read_ch == total_ch` and Done without any detail-page open. The rollup MUST reuse `saved_stats_update` + `saved_read_rollup` (same composition as the detail path) and MUST run only on the bit0 flip.

#### Scenario: Read to the end in the reader

- **WHEN** the user turns the last page of a chapter in the reader
- **THEN** the saved row's read_ch counts that chapter and bit1 (Done) lights up as soon as read_ch reaches total_ch

#### Scenario: Done on the last chapter

- **WHEN** the final unread chapter's last page is turned
- **THEN** the library card shows DONE without the user opening the detail page

#### Scenario: Mid-chapter page turn

- **WHEN** the user turns a page inside a chapter that is not finished
- **THEN** the saved row is not rewritten; read_ch and the Done bit stay unchanged

