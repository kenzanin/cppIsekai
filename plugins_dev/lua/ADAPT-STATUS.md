# goIsekai -> cppIsekai plugin adaptation — FINAL

Contract: the 8 goIsekai sources. Status per 2026-11-29 04:00.

## Green (verified end-to-end via daemon :8090)
- mangaread, mangakatana, mangasushi, mangafire, mangabuddy  (pre-existing, search verified)
- mangadex, mangapill, ksgroupscans, kunmanga_online, komix_to, mangafreak (this pass; mangafreak ported from goIsekai Lua, all 4 methods green)

## Written, verify-pending (origin 522 / CF challenge all night)
- mangakakalot — main.lua ported (madara markup); search/chapters/pages/detail coded; daemon returns fetch-failed because the site itself is down. Re-run: curl search/story/x until 200, then /plugin/mangakakalot/*.

## Parked (outside contract, partial)
- madarascans — search/chapters/detail parsers proven against live HTML (series/<slug>, -chapter-N/); pages blocked: violet/ts-reader loads images via JS. Resume by reading the theme's reader bundle for the images endpoint.
- onisaga — 403 CF bot-check, preflight only.
- roliascan/zeroscann/mangatown/mangapark — not started (out of contract).

## Gotchas (persisted to anam)
- host.http NEEDS user_agent or 403.
- /plugin/* responses are stale-cached: POST /plugins/cache-clear after every lua edit.
- mangafreak: ww3 host, /Find/<q_underscored>, chapter ids "SLUG:Read1_...", images img#gohere.
- mangakakalot family: alternate domains (.gg CF-challenged, chapmanganato 522) — retry later.
