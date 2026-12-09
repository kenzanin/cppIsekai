## ADDED Requirements

### Requirement: REQ-MANGA-DETAIL-PAGE-ACTIVE

Every toggle control on the manga detail page SHALL render a visible on-state, distinct from its off-state, without requiring hover or a click. The state SHALL be exposed to assistive technology as `aria-pressed`.

#### Scenario: dim toggle shows its state

- **WHEN** the user dims the cover and the page repaints
- **THEN** the Dim + blur toggle renders in the emerald on-state and reads `aria-pressed="true"`

#### Scenario: enrichment panel lights its button

- **WHEN** the detail or cover candidate panel is open
- **THEN** the button that opened it renders in the on-state until the panel closes

