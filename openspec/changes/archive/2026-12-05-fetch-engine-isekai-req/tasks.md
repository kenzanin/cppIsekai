# Tasks

- [x] 1.1 Vendor `third_party/isekai-req` (ABI header, library, rci library) with ignore rules
- [x] 1.2 Replace the wreq dlopen table with `isekai_client_new` + `isekai_request_opts`; rename to `fetch_engine`
- [x] 1.3 Delegate profile resolution to `isekai_profile_canonical` and learn the Chrome ceiling from `isekai_profiles`
- [x] 1.4 Add `[fetch] engine` and wire the three-engine dispatch through `fetch::sync`
- [x] 1.5 Route library log lines into spdlog with the level mapping
- [x] 1.6 Cover with tests (profile resolution, engine switch, guard pass-through, hermetic jar) and verify all three engines live
