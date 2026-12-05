# Tasks

- [x] 1.1 add the #busy-overlay node and window.busyOverlay counter to the shared feedback partial (120 ms delay, htmx hooks)
- [x] 1.2 cover full-page loads from parse time until window.load, excluding /read/
- [x] 1.3 bind the detail page spinner to its own loading flag and reset it on the failure path
- [x] 1.4 add the reader decode-aware spinner (okList/viewReady/busy, paged and spread only, reset on chapter change)
- [x] 1.5 replace the opacity tricks: page indicator pill and library plugin/status badges at bg-black/75
- [x] 1.6 rebuild js/css bundles and pack assets, relock template goldens, run xmake test and verify in the browser
