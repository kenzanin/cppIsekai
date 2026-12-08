## D1 -- copy the site's search params instead of approximating

Weight arrays must match `query_by` length, so the three arrays travel together; adding `acronyms` without weights raised noise.

## D2 -- base filter mirrors the site

`views:>0 && hidden:!=true` (41128 -> 41104 docs). The adult filter the capture carries is not copied: the host has no adult toggle.

## D3 -- credits split on the site's own tag

`authors[].type` is Author or Artist on every observed entry; one person may hold both.

## D4 -- release_at from `released`

39 of 40 payloads carry epoch ms; null becomes 0 through the existing epoch_ms helper.