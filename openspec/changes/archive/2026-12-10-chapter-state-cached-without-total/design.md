## D1: cached is a disk fact, total is a store fact

The two counters answer different questions. `cached` is "how many page files exist for this chapter's dir" -- a filesystem walk the route already does. `total` is "how many pages the site says this chapter has" -- known only after a parse persists `chapter_pages` rows. Coupling them was the bug: the prefetch worker can make the first true while the second is still unknown.

## D2: emission rule lives in a header

`chapter_cache_fields(total, cached) -> {optional<int> total, optional<int> cached}` sits in `src/http/state_fields.hpp` so the rule is testable without a crow app or a daemon. The route only serializes what it returns.