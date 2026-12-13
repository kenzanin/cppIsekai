# Tasks

- [x] 1.1 Manifest: parse image_concurrency (optional int), carry it through PluginInfo and Host::ImageFetch
- [x] 1.2 Cache: replace the per-host mutex gate with a per-(host, plugin) counting_semaphore sized from the plugin limit
- [x] 1.3 Wire image_fetch -> Cache so img_ensure consults the per-plugin limit
- [x] 1.4 test_cache: concurrency=2 host admits two overlapping fetches, third waits
- [x] 1.5 test_cache: omitted limit stays serial and cross-plugin fetches on a shared host gate independently
- [x] 1.6 Set mkissa main.json image_concurrency=3; full suite green
- [x] 1.7 Live-verify mkissa chapter prefetch fans out with 3 in-flight without 403s
