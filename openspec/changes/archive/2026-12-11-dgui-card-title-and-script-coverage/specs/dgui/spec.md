## ADDED Requirements

### Requirement: REQ-DGUI-40

The DGUI library and search cards SHALL render the title as a single clipped line (trailing "..", full text in the hover tooltip) instead of a nested scrollable child, and SHALL clip the plugin label so it never overlaps the right-aligned progress text.

#### Scenario: overflowing title

- **WHEN** a library or search card title is wider than the card
- **THEN** the card shows one clipped line ending in ".." and the full title on hover

#### Scenario: short title

- **WHEN** a title fits the card width
- **THEN** the card shows it unchanged

#### Scenario: multibyte title

- **WHEN** the title carries Japanese or Arabic script
- **THEN** the clip lands on a codepoint boundary so no glyph is split into mojibake

#### Scenario: plugin label next to progress

- **WHEN** the plugin display name is wider than the space left by the right-aligned progress
- **THEN** the label is clipped so the two never overlap

### Requirement: REQ-DGUI-41

The DGUI font chain SHALL merge an Arabic-script face into the same ImFont as the Latin/icons and CJK faces, so a title in Arabic script renders glyphs rather than fallback boxes.

#### Scenario: kurdish title

- **WHEN** a title carries Arabic-script codepoints (U+0600..U+06FF)
- **THEN** the glyphs render from the merged Arabic face instead of fallback boxes

#### Scenario: existing scripts unchanged

- **WHEN** the font chain gains the Arabic merge
- **THEN** ASCII, Font Awesome icons and CJK still resolve from the same single ImFont

