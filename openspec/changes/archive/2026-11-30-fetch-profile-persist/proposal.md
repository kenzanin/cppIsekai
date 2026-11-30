# fetch-profile-persist

## Why

Profile / UA / tls_client settings today live in three places: per-call opts in
plugin code, the host-wide `plugin.fetch_profile` ini knob, and (for the
tlsclient engine) profile mapping inside src/fetch. A plugin author who wants a
specific fingerprint or UA for one site must hardcode it at every call site or
edit the host ini. User asks: persist all tls_client-related settings per
plugin in `main.json` / `config.json`.

## What Changes

- Per-plugin manifest keys in `main.json` (static defaults, plugin author):
  `fetch_profile`, `user_agent`, `tls_client`.
- Per-plugin user overrides in `config.json` (host reads once at load,
  exposed via host.config.get): same keys; precedence `config.json` >
  `main.json` > host ini `plugin.fetch_profile` > live default.
- Plugin pin beats per-call `opts.profile` for tls-client fields? NO — per-call
  stays highest for `profile` (existing D2 unchanged). New keys only set
  defaults when call omits them.
- `tls_client` object schema (all optional): `profile`, `user_agent`,
  `header_order`, `follow_redirects`, `timeout_ms`, `proxy`, plus
  tls-client-native fingerprint fields (to be finalized in design.md D2
  after checking src/fetch/tlsclient/main.go spec fields).
- Wire defaults into src/fetch dispatch (tls-client backend reads effective
  values; curl-impersonate backend reads profile + UA only).

## Capabilities

- fetch-profile-persistence

## Impact

- src/plugin/plugin_load_scan.cpp (read keys at load, merge config.json)
- src/fetch/fetch.hpp / fetch_tlsclient.cpp (defaults when call omits)
- plugin ABI unchanged (opts.profile still wins per-call)
- Host ini `plugin.fetch_profile` remains fallback after plugin keys