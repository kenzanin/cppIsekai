## Why
Manga detail had a generic 'clear plugin API cache' button on the wrong surface, and no per-title image cache clear. A poisoned per-index image cache (pages stored by index, not URL) can survive a correct page list and show scrambled pages.

## What
Move generic API cache clearing to Settings, add a per-title image cache clear on manga detail (Web + DGUI), and keep it scoped to one (plugin, slug). Add a Settings clear-all image action backed by `purge_all_images()`.

## Capabilities
- MODIFIED image-cache: per-title and all-image purge routes/actions
