# dgui-library-sections

The DGUI Library view renders one flat grid with a single "Hide Done" checkbox. The Web grid has a two-section layout (Pinned + Library), a Web-parity toolbar, and pagination (columns x 5 rows per page, Pinned unpaged). This change brings the DGUI Library to the same behaviour.

Scope: DGUI only. No route, template, or store change. GET /api/library gains one additive field (dup_group).