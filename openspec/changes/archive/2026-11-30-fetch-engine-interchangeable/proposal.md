## Why
The fetch gate currently hardcodes the linked chrome curl-impersonate engine. Earlier probes proved system libcurl and the vendored firefox (NSS) build each complete a request when loaded alone, while chrome+ff in one process faults. Engine choice must therefore be per-process.

## What Changes
Add an xmake option `fetch_engine` (chrome|firefox|system, default chrome) that selects which vendored/system .so is linked, and a `CPPISEKAI_FETCH_ENGINE` define. `fetch_curl.cpp` compiles the matching function table: chrome and firefox link the chosen impersonate lib; system links plain libcurl with impersonation disabled. `fetch::sync` uses the linked engine and the existing system path for `req.plain`.

## Capabilities
fetch gate, config/build selection.