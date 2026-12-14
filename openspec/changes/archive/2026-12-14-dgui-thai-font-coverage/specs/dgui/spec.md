## MODIFIED Requirements

### Requirement: REQ-DGUI-47

The DGUI shared ImFont SHALL cover Thai codepoints from an installed Noto Sans Thai face, so Thai titles render glyphs instead of fallback boxes.

#### Scenario: thai title glyphs present

- **WHEN** init_style_and_fonts() runs on a host with Noto Sans Thai installed
- **THEN** the single ImFont has glyphs for Thai consonants and vowels (ก, า, ะ, ุ)

