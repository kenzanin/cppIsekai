# web-ui Specification

## Requirements


### Requirement: REQ-UITHEME-1

Native form controls and select popups SHALL be legible: the page declares its color scheme and option elements carry an explicit background and text color.

#### Scenario: dark dropdown legible

- **WHEN** a select popup opens in the dark theme
- **THEN** option text contrasts with the popup background

#### Scenario: light dropdown legible

- **WHEN** a select popup opens in the light theme
- **THEN** option text contrasts with the popup background

### Requirement: REQ-UITHEME-2

The UI SHALL offer a light/dark theme switch in the header, persisted per browser profile, default dark, applied before first paint.

#### Scenario: default dark

- **WHEN** no theme is stored
- **THEN** html has data-theme=dark

#### Scenario: switch persists

- **WHEN** the user picks light and reloads
- **THEN** the page loads with data-theme=light and no dark flash