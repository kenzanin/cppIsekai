## ADDED Requirements

### Requirement: REQ-DGUI-35

The reader canvas MUST keep its mouse navigation live while the visible page image has failed: a tap in the left/right zone turns the page and a tap in the centre zone toggles the chrome, exactly as when the image renders. A failed page MUST NOT leave the reader with no mouse affordance.

#### Scenario: tap turns the page on a failed image

- **WHEN** the visible page image failed to load and the user taps the right zone
- **THEN** the reader advances to the next page (or wraps to the next chapter at the chapter end)

#### Scenario: tap reveals the chrome on a failed image

- **WHEN** the chrome is hidden and the visible page image failed to load
- **THEN** a centre tap shows the chrome so the page bar and chapter nav are reachable

