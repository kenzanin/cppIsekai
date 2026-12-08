# dgui-enrich-picker-parity — design

## D1: SRC is just another EnrichCandidate

The Web wizard's `source` pseudo-source is the scraper's raw detail envelope,
read through `GET /plugin/<plugin>/detail?id=<slug>`. Reusing
`parse_enrichment_candidate` on that envelope (accepting `name` as the title
spelling and `cover`) keeps one parser, so the SRC row behaves like any other
source in the merge. It is prepended so website values win dedupe collisions,
matching the Web order `['source', ...enrichSources]`.

## D2: merge helpers are pure header functions

`merged_titles`, `merged_names`, `merged_synopses` and `wizard_key` live in
`view_detail.hpp` next to the parser, so the merge rules (source order,
normalized dedupe, main titles first) are unit-testable without ImGui.

`wizard_key` folds to ASCII lowercase alnum words. The Web uses `\p{L}`, which
C++ cannot do without ICU; plugin names are ASCII enough in practice.

## D3: chips mirror the Web toggle semantics

Scalar fields (title, synopsis, cover) replace on click; clicking the already
chosen chip removes the key. Name/tag fields union on click and remove the key
when the resulting list is empty. Both map onto the existing full-overwrite
`POST /api/enrichment/chosen`: `ChosenPatch::remove` erases keys from the merged
overlay instead of writing `null`/`[]`, which the server whitelist would reject
or store as an empty override.

## D4: the picker stays open after a save

The old flow closed the window on every apply because it was one-shot ("Use
all"). Chip toggling is incremental, so `apply_chosen` keeps `enrich_kind_`
set and the follow-up `load_manga` refreshes `chosen_json_`, which the next
frame re-parses for the highlight state (`ChosenNow`).

## D5: covers stay grouped

Cover candidates are per-source grids because each source's image needs its own
referer (`/cache/img?...&plugin=<source>`). Merging them into one grid would
lose that. The SRC grid lists the website's own cover from the detail envelope.
