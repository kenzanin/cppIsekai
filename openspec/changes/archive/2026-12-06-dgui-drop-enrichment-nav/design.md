## D1: Delete, do not hide
EnrichmentView, its parsers (EnrichSource, parse_enrich_sources, enrich_reset_body) and View::Enrichment are removed outright instead of left unreachable. Dead view code plus its tests is the cheapest thing to delete; keeping it would need a nav toggle nobody asked for.

## D2: Enrichment capability unchanged
The daemon endpoints (/api/enrichment, /api/enrichment/<source>/<kind>, /api/enrichment/reset) and the Detail view's Alt Detail / Alt Cover flow are untouched. Only the duplicated DGUI page goes.