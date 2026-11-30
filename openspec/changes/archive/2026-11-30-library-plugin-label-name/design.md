D1: use the plugin registry already loaded by `home_context`; build an id→name map and add `plugin_name` to each `saved_list` row.
D2: `templates/grid_body.mustache` overlay button text and aria-label use `{{plugin_name}}` with `{{plugin}}` fallback for orphan/unknown plugins. Keep `setPlugin('{{plugin}}')` and logo URL on id.
D3: unknown, disabled or missing registry entries fall back to id — never blank, never failed render.
D4: no new dependency, no config knob, no stored data change.