# Tasks

- [x] 1.1 add `fetch_engine=tlsclient` to xmake (no curl-impersonate link) and the `fetch_tlsclient_lib` config knob
- [x] 1.2 `src/fetch/fetch_tlsclient.cpp`: dlopen `RTLD_NOW|RTLD_LOCAL`, resolve `tlsc_fetch`/`tlsc_free` into a fn-table, one-time load, JSON spec/result
- [x] 1.3 profile map (curl profile string -> tls-client key) as a pure header helper, foreign family degrades to engine default
- [x] 1.4 route `fetch::sync()` to the tls-client backend, keeping the loopback proxy exemption and renderer branch
- [x] 1.5 in-repo Go shim `fetch/tlsclient/` (`go build -buildmode=c-shared`) or documented prebuilt `.so`; UA/header defaults per profile family
- [x] 1.6 unit tests for the profile map and engine dispatch; `xmake -y` and `xmake test` green
- [x] 1.7 record spike findings and the decision in OKF, then validate the change
