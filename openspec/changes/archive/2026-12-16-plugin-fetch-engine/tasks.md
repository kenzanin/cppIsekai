# Tasks

- [x] 1.1 FetchDefaults gains an engine field
- [x] 1.2 apply_fetch_defaults reads fetch_engine from the manifest object
- [x] 1.3 apply_fetch_defaults reads fetch_engine inside tls_client
- [x] 1.4 scan_dir copies the manifest engine pin into the runtime defaults
- [x] 1.5 scan_dir lets config.json override the engine pin
- [x] 1.6 fetch::Request gains an engine field
- [x] 1.7 engine_fetch resolves the effective engine per request
- [x] 1.8 cache the chrome ceiling per engine
- [x] 1.9 resolve_profile takes the effective engine
- [x] 1.10 test: a pin resolves on the pinned engine profile list
- [x] 1.11 test: an unknown pin falls back to the configured engine
- [x] 1.12 plugin::fetch_sync forwards defaults.engine
- [x] 1.13 document the main.json key in fetch_defaults.hpp
