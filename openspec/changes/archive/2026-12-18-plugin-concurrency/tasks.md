# Tasks

- [x] 1.1 Swap Runtime.mu for a counting_semaphore keyed from manifest concurrency
- [x] 1.2 Clamp admitted count to 1..8 at scan; warn on coerce/clamp
- [x] 1.3 Acquire/release the semaphore inside Host::call; delete the per-Runtime mutex
- [x] 1.4 Add concurrency-2 lua fixture `parallel` (sleep-latch handle)
- [x] 1.5 Test: stock `good` fixture stays solo (call 2 completes only after call 1 returns)
