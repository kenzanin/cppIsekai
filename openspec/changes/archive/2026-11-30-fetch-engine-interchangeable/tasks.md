# Tasks

- [x] 1.1 Add xmake `fetch_engine` option (chrome|firefox|system, default chrome) with CPPISEKAI_FETCH_ENGINE define and per-engine CURL_SO link/rpath.
- [x] 1.2 Compile fetch_curl.cpp function tables per engine; remove the unconditional extern curl_easy_impersonate for the system build.
- [x] 1.3 Route fetch::sync through the linked engine table; keep plain requests on the system TLS path.
- [x] 1.4 Add pure unit coverage for engine selection/profile family and run xmake -y + xmake test.
- [x] 1.5 Record the verified per-engine probe findings in OKF.
