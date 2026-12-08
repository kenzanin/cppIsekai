D1. Page list comes from the RSC payload. Chapter pages render `<div data-index>` placeholders and ship the real URLs as `\"url\":\"/img/p/<token>\"` inside `self.__next_f.push` chunks, so the regex targets `/img/p/` paths directly: covers use `/img/<base64>` and og:image uses `/img/og/`, so nothing else matches.

D2. Chapter URLs are root-level (`/<slug>-chapter-N/` or `/<slug>-ch-N/`), not nested under `/series/`. Composite id is therefore `slug:token`, and `pages()` fetches `/<token>/` without needing the slug.

D3. Detail page also lists "Latest" rows for other series. `chapters()` filters rows by the `slug-` prefix so foreign titles never leak into the list; row numbers come from `Ch. <!-- -->39` (React comment splits the label) and are sorted ascending.

D4. Relative ages are rendered without the word "ago" ("3 months", "8 days"). `rel_epoch()` appends " ago" before handing the label to `host.text.date_epoch`, since the host parser only accepts the "N unit ago" form.

D5. Query and genre are independent filters the site honours together (`?q=&genre=`), unlike readmanga. Genre names are resolved to slugs against the served `<option>` list because labels do not map mechanically ("Girls' Love" → girls-love, "One-shot"/"Oneshot" both exist).

D6. Listing is 24 cards per page (not the host's total/12 guess), so `search` reports `pages = ceil(total/24)`. Total comes from the "N results" line.

D7. Covers are proxied through the site (`/img/<base64>?w=320`), so cover URLs are made absolute against the site origin and served by the host image cache; measured ratios cluster at 0.70-0.75, hence thumb_ratio 0.72.

D8. Genres come from the filter select on `/search/`, which carries live counts; the empty "All genres" option is skipped.