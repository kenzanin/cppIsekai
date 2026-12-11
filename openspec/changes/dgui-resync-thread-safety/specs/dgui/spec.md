## ADDED Requirements

### Requirement: REQ-DGUI-38

Shared GUI hand-off state is thread-safe: the plugin label map is guarded by a mutex and the redraw request is atomic, because both are written on the BackgroundWorker thread and read on the render thread.

#### Scenario: a resync fills plugin labels while a frame renders

- **WHEN** the resync fetch on the worker thread stores plugin names while the render thread labels a sidebar row
- **THEN** the store and the lookup are serialised by the map's mutex, so no insert can race a find

#### Scenario: a worker asks for a redraw

- **WHEN** an admin view task on the worker thread sets request_redraw
- **THEN** the render thread observes it atomically and posts exactly one extra frame

