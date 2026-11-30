# fetch-profile-persist — Design

## Context

Existing D2 (okf-decisions_fetch-profile-gate): per-call opts.profile >
plugin.fetch_profile ini > live default, read at call time. Plugin manifests
(main.json) already accept unknown keys (error_on_unknown_keys=false) but
nothing reads fetch-related keys. config.json is optional per plugin, parsed
once at load, exposed via host.config.get, never read by the loader for
anything else.

## D1 — Storage split

- main.json = plugin author defaults (shipped with plugin).
- config.json = user overrides (gitignored, never read by loader today;
  this change reads it once at load for fetch keys only).
- Host ini plugin.fetch_profile stays last fallback.

## D2 — Key schema

Keys at top level AND/OR nested under `tls_client`. Final field list =
intersection of what src/fetch/tlsclient/main.go forwards to
tls-client v1.18.1 (profile, user-agent defaults, header order, redirects,
timeout, proxy) — decide exact list in tasks before coding. UA: single string;
empty = library default per profile family.

## D3 — Precedence

per-call opts > config.json > main.json > host ini > live default.
Unknown keys ignored. Invalid values warn + ignore (never fail plugin load).

## D4 — YAGNI

No new host knob. No CLI. Reuse existing profile mapping
(tlsclient_profile()). ponytail: key list frozen to what main.go forwards.