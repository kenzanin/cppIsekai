## ADDED Requirements

### Requirement: REQ-DGUI-26

Every sidebar row SHALL start its icon at the same left x with the label immediately after it, and a row carrying a count SHALL right-align that count inside the row; the active row keeps the emerald bar and tinted background.

#### Scenario: nav rows align

- **WHEN** the sidebar renders Library, Pinned, Search, Plugins, Settings and Logs
- **THEN** each row draws its glyph at the left padding with the label after it, never centered

#### Scenario: summary counts right-aligned

- **WHEN** a summary row carries a count
- **THEN** the count sits at the right edge of the row and the label stays left

### Requirement: REQ-DGUI-27

Plugin navigator rows SHALL use the plugin logo as their icon when the daemon serves a decodable image and the puzzle glyph otherwise, and SHALL NOT schedule a logo fetch for a row outside the visible clip rect.

#### Scenario: logo present

- **WHEN** /plugin/<key>/logo returns a PNG, JPEG or WebP
- **THEN** the row draws that texture in the 16px icon slot

#### Scenario: logo missing or SVG

- **WHEN** the route 404s or returns SVG bytes
- **THEN** the row draws the puzzle glyph and keeps its label

#### Scenario: offscreen rows

- **WHEN** the navigator scrolls a row out of view
- **THEN** no logo fetch is scheduled for that row

