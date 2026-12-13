D1: generation counter, not cancellation. The worker is a single-threaded FIFO (BackgroundWorker), so a newer fetch queues behind the older one; cancelling the HTTP call would need a second seam. The counter is enough: only the newest generation publishes.

D2: `searching_` still means "the newest fetch has not settled". A superseded reply returns before touching it, so the spinner stays up until the current query answers.

D3: the render-side gate goes away. Disabling Search on `searching` duplicated the drop in fetch() and hid it from tests.