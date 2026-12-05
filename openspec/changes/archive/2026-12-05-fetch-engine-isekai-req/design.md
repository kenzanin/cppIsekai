## D1 — one library, three engines, no build-time choice

The engine is a runtime knob (`[fetch] engine`) because the three transports answer
different failure modes (fingerprint mismatch vs TLS rejection vs JS challenge) and only
operators know which site needs which. The old compile-time `fetch_engine` option and its
unused `CPPISEKAI_FETCH_ENGINE` define are deleted.

## D2 — profile spelling belongs to the library

`isekai_profile_canonical(name, engine)` already folds case, spaces, dashes and
underscores per engine (`chrome_131` -> `chrome131`, `firefox_135` -> `firefox135`,
`safari_ios26_2` unchanged). Keeping our own table duplicated that knowledge and drifted:
the old table clamped `chrome150` to `chrome149` but also silently downgraded
`firefox_135` to the engine default.

The library logs an ERROR when a name is not available, so an over-ceiling Chrome pin
(`chrome150` on wreq) is clamped by the host *before* the resolver runs. The ceiling is
read once from `isekai_profiles()` rather than hardcoded, so a library update that adds
Chrome 152 moves the default with it.

Family shorthand that has no canonical key (`ff153`, `tor145`) maps to that family's
newest profile instead of the Chrome default, so a Firefox pin keeps meaning Firefox.

## D3 — the cookie jar stays host-owned

Verified against a local listener: with no explicit `Cookie` header the rci engine resends
cookies from one host to another (upstream jar is host-blind), while wreq filters by domain.
With an explicit `Cookie` header both engines send exactly what the host wrote — so the
Netscape jar, the `Cookie` injection and the `Set-Cookie` merge stay exactly as they were,
and the library's own jar is never used for a request.

## D4 — client cache key

Clients are cached by engine + resolved profile + jar path, plus the proxy on rci: that
engine takes proxy/timeout at construction and rejects per-request options, so a client
cannot be shared across proxies. Timeout for rci therefore comes from the construction
options (30 s), not from the per-request value.

## D5 — logging

`isekai_set_log_sink` routes library lines into spdlog with the level mapped one to one.
The library level follows `[log] level` but never above `warn` unless spdlog is at
debug/trace: one line per request at info would bury the daemon log. The gate's own
per-request debug lines are deleted — the library emits them now — and only client creation
(jar path) is still logged by the host.