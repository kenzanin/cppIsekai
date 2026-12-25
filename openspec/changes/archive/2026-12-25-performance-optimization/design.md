D1 Log rotation is size-based and opt-in via config; default threshold keeps logs bounded without changing log level. D2 SQLite keeps one connection and uses WAL + synchronous=NORMAL + busy_timeout; page/chapter batch writes must be transactional. D3 Image derivatives are generated on demand and cached separately from originals; reader pages remain full-resolution. D4 Frontend adds lazy/async image loading only; no layout or toggle semantics change. D5 Startup cache scan moves off the first-request path once the daemon is ready. D6 Plugins get single-flight per cache key before considering parallelism; detail+chapters can run concurrently. D7 Build acceleration (ccache/unity) is developer-only and not required at runtime.

## Measurements (task 1.7)

Measured 2026-12-25 against the rebuilt daemon on localhost:8090 (warm cache where noted):

- boot to /health 200: ~590 ms
- /health: 0.46-0.85 ms (5 samples)
- /api/library: 75-88 ms (5 samples)
- /: 70-121 ms warm (5 samples); 3.27 s on the first render (one-time app/cover warmup)
- chapter_pages_replace is one transaction and the store opens with WAL + busy handler; test_store covers atomic replace and waiting on a held writer.
- cover transcode already resized to cover_max_px and cached separately; vips cache is now bounded (64 operations / 128 MiB).
- boot image cache indexing runs on a background thread (ready() flips after the walk), while health stays responsive.

Pre-change latency numbers were not captured under an identical cache, so these are post-change baselines; the synchronous boot scan and unbounded vips cache were the pre-change failure modes addressed.