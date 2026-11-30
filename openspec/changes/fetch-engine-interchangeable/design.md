## D1 - one linked engine per process
`fetch_engine` is a build-time xmake option; the binary links exactly one engine. No dlmopen/RTLD coexistence: probes showed chrome(BoringSSL)+ff(NSS) interpose and crash in curl_multi_perform/ERR_clear_error.

## D2 - function-table seam
Keep `CurlApi` (fetch_internal.hpp). `linked_api()` returns chrome/ff/sys table by `CPPISEKAI_FETCH_ENGINE`. Each table uses the same 8 entry points; the system table sets `easy_impersonate=nullptr`.

## D3 - profiles
Chrome-family targets remain dynamic via curl_easy_impersonate. Firefox build accepts ff91esr/95/98/100/102/109/117; system engine ignores the profile.

## D4 - ponytail ceiling
Runtime switching between engines would require an out-of-process fetch helper; add only if per-process builds prove insufficient.