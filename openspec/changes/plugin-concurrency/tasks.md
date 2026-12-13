# Tasks

- [ ] 1.1 Swap Runtime.mu for a counting_semaphore keyed from manifest concurrency
- [ ] 1.2 Clamp admitted count to 1..8 at scan; warn on coerce/clamp
- [ ] 1.3 Acquire/release the semaphore inside Host::call; delete the per-Runtime mutex
- [ ] 1.4 Add concurrency-2 lua fixture `parallel` (sleep-latch handle)
- [ ] 1.5 Timing test: two overlapping calls to `parallel` finish in ~one sleep
- [ ] 1.6 Timing test: third call to `parallel` waits until a slot frees
- [ ] 1.7 Timing test: stock `good` fixture stays solo (call 2 completes only after call 1 returns)
