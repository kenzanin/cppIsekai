# Tasks

- [x] 1.1 Add plugin id→name lookup in `home_context` and expose `plugin_name` on `saved_list` rows without changing stored data.
- [x] 1.2 Update `templates/grid_body.mustache` overlay button label/aria to `{{plugin_name}}` with `{{plugin}}` fallback; keep `data-plugin`, `setPlugin`, and logo URL on id.
- [x] 1.3 Update golden grid fixture/test expectations for the name label and add one unknown-plugin fallback case.
- [x] 1.4 Run `xmake -y` and full `xmake test`; confirm library page still filters by id and orphan covers render.
