---
name: okf-protected-comic-site-plugin
description: Use when adding or repairing an okf Lua comic/manga plugin for a host protected by Cloudflare/WAF, a scroll-gated reader, or a strict-Referer CDN.
---
# Porting a Cloudflare-Protected Comic Site as an okf Plugin

1. Scaffold the plugin as a folder under `plugins_dev/lua/` named after its id and symlink it into `data/plugins/` [fact:okf-architecture_readcomiconline-plugin]
2. Declare in the manifest exactly the capabilities implemented (search/detail/chapters/pages/genres) and only non-secret fields like `site_url` [fact:okf-architecture_readcomiconline-plugin]
3. Keep secrets (`user_agent`, `cookie`/clearance) in the gitignored `config.json` read via `config.get`; operators refresh by file edit + restart, no host code change [fact:okf-architecture_readcomiconline-plugin]
4. For Cloudflare-protected hosts, capture a HAR in real Chrome and replay the `cf_clearance` + session cookie pair bound to the captured UA: plain HTTP with it returns 200, without it CF 403 [fact:okf-architecture_readcomiconline-plugin]
5. If a secret ever lands in the manifest of a public repo, treat it as exposed: remove it from HEAD and rewrite history or rotate the cookie separately [fact:okf-architecture_readcomiconline-plugin]
6. Scrape search/detail/chapters/genres from server-rendered markup via `host.http.fetch` with `profile="lightpanda"` (plain lightpanda fetch renders SSR + client markup); these need no new host code [fact:okf-decisions_comix-adoption-route-2026-11-16]
7. When a reader defers page images until viewport scroll (0 `<img>` in the headless dump, preload injection doesn't help), ship a scroll-harvest script inside the plugin and run it via `host.browser.evaluate(url, script)` [fact:okf-decisions_comix-adoption-route-2026-11-16]
8. Set Referer policy by CDN behavior: same-domain CDNs rely on the host's domain-matched Referer with no manifest override; CDNs that 403 on any Referer need `"image_referer": "none"` so curl skips `--referer` [fact:okf-architecture_readcomiconline-plugin] [fact:okf-decisions_comix-adoption-route-2026-11-16]
9. Avoid the paid-for traps: RE2/host patterns take `\.` and plain `-` (never Lua `%.`/`%-`), JSON is the global `json` table (no `host.json`), and `host.log` has only `error`/`info` [fact:okf-architecture_readcomiconline-plugin]
10. For WAF cookies needing a Turnstile solve that never completes headless in lightpanda, solve once in the user's real Chrome, export cookies to the jar, load them with `--cookie` at every boot, and re-solve manually on expiry [fact:okf-decisions_comix-turnstile-token-2026-11-17]
