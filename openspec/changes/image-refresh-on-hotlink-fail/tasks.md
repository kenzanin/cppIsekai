# Tasks

- [x] 1.1 image-cache REQ-7: add img_ensure_reply in http_api_content_img.cpp (fetch-fail branch schedules the time-gated page-list refresh)
- [x] 1.2 image-cache REQ-7: unit-test the trigger gate in test_http_img
- [x] 1.3 image-cache REQ-7: wire /cache/img route in http_api_content.cpp to img_ensure_reply
- [x] 1.4 image-cache REQ-8: retry-once-with-buster in static/reader.js page <img> @error handler
- [x] 1.5 image-cache REQ-8: rebuild reader.mustache golden if markup changed
- [ ] 1.6 image-cache REQ-7/8: full suite green + zero-warning build; archive change
