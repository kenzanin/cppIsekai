## Why

`third_party/wreq-ffi` pinned the daemon to one transport and one hand-written profile
table. `third_party/isekai-req` replaces it with one C ABI over three engines (wreq,
system libcurl, rust-curl-impersonate) and owns profile spelling via
`isekai_profile_canonical`. The host keeps its cookie jar and its log surface; everything
else moves behind the library.

## What changes

- `[fetch] lib` (was `fetch_wreq_lib`) points at `libisekai_req.so`; the old
  `third_party/wreq-ffi` tree is deleted.
- New `[fetch] engine` knob: `wreq` (default) | `curl` | `rci`.
- `fetch::wreq_profile()` (30-line legacy table) is deleted; `fetch::resolve_profile()`
  asks the library and clamps over-ceiling Chrome pins using the library's own profile list.
- `plugin::checked_profile()` no longer maps anything: it only fills an empty default and
  lets renderer names through.
- Library log lines are routed into the daemon logger through `isekai_set_log_sink`.

## Impact

Cookie jars, the JSON plugin ABI, the image cache and the renderer branch are unchanged.
Runtime dependency added: system libcurl + OpenSSL 3.5 (the library links them); engine
`rci` additionally needs `librust_curl_impersonate_ffi.so` beside the library.