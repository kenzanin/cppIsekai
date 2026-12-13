## ADDED Requirements

### Requirement: REQ-DGUI-45

The Plugins view row-number cell SHALL be a click target: clicking #N selects the Nth plugin in filtered order as the Search page's plugin and switches to the Search view, without firing a search. Hovering the number SHALL show a hand cursor and a tooltip naming the plugin.

#### Scenario: number click opens search with that plugin

- **WHEN** the user clicks the # cell of a row in the Plugins view
- **THEN** state.active_view becomes Search and the Search plugin combo shows that plugin's name

#### Scenario: no search is fired

- **WHEN** the number click switches to Search
- **THEN** no plugin search request is issued and the previous result set is left as it was

#### Scenario: unknown key falls back

- **WHEN** the selected plugin key is absent from the enabled plugin list
- **THEN** the Search page selects the first enabled plugin instead of rendering an empty combo

#### Scenario: hover affordance

- **WHEN** the pointer is over the # cell
- **THEN** the mouse cursor is a hand and the tooltip names the plugin

