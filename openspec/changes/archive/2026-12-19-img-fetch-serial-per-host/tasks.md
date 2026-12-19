# Tasks

- [x] 1.1 Serialize Cache::img_ensure remote page-image fetch per URL host via a per-host mutex map
- [x] 1.2 test_cache: same-host concurrent misses never overlap their fetch_() sections
- [x] 1.3 test_cache: different-host misses and warm hits bypass the gate
- [x] 1.4 Live-verify mkissa ch14 p4/p5 load with one in-flight fetch per host
