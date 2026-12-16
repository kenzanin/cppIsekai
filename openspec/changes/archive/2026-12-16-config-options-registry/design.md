## D1 -- Options live on the Entry, not in a second table
`Entry.options` (comma-separated, "" = free text) is the only list. `cache.image_format` and `log.level` declare theirs there; the UI reads `options` from GET /config instead of its own ENUMS map. Enum semantics stay UI-side (a dropdown hint); the host does not reject out-of-list values on save -- same leniency as today (server validates type/min, not enum membership).

## D2 -- Restart is a registry flag
`Entry.restart = true` marks knobs whose effect needs a daemon reboot (the ones the HTTP layer only reads at boot: port, paths, cache sizing, log level, assets). `plugin.fetch_profile` stays restart=false (applied live by `plugins.set_default_profile`). Projected as `restart` in GET /config; the web script uses it instead of its RESTART set. The old LIVE set is dropped: "no restart badge" is the live signal, and an "applied live" badge on every other row is noise. This trims the settings-page "Restart and live hints" requirement to the restart badge only.

## D3 -- fetch_profiles is registry knowledge too
The `[plugin] fetch_profiles` ini list (a UI-only feed, deliberately not a knob) and its built-in fallback are config knowledge, so they become `config::fetch_profiles(ini_path)` and `config::fetch_profile_fallback()` in src/config. The HTTP handler keeps only JSON shaping. `plugin.fetch_profile`'s `options` stays empty -- its choices are that ini list, resolved by the UI through the `fetch_profiles` field, exactly as today.

## D4 -- Desktop parity for the restart hint
`dgui::ConfigKnob` gains `restart`; `dgui::config_enum` returns `k.options` split on ','. The desktop Settings table renders the same restart hint text as the web row.